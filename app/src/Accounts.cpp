// SPDX-License-Identifier: MIT
#include "Accounts.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <bb/cascades/Application>
#include <QTextStream>
#include <QUrl>
#include <bb/system/Clipboard>
#include <sys/stat.h>
#include <time.h>

static QString toQ(const std::string &s) { return QString::fromUtf8(s.data(), int(s.size())); }
static std::string toStd(const QString &s) { const QByteArray b = s.toUtf8(); return std::string(b.constData(), size_t(b.size())); }

static qint64 nowSeconds()
{
    return qint64(time(0));
}

static const char *const KeyFileName = "/accounts.key";
static const char *const DataFileName = "/accounts.dat";
static const char *const LegacyFileName = "/accounts.txt"; // 0.1.0, unencrypted

static bool readFile(const QString &path, std::string *out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray b = f.readAll();
    out->assign(b.constData(), size_t(b.size()));
    return true;
}

// Write next to the target, then rename, so a crash never leaves half a file.
static bool writeFileAtomic(const QString &path, const std::string &data)
{
    QFile f(path + ".new");
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    chmod(QFile::encodeName(f.fileName()).constData(), 0600);
    const bool ok = f.write(data.data(), qint64(data.size())) == qint64(data.size()) && f.flush();
    f.close();
    if (!ok) {
        QFile::remove(path + ".new");
        return false;
    }
    QFile::remove(path);
    return QFile::rename(path + ".new", path);
}

// Overwrite a plain-text file with zeros before deleting it.
static void shredFile(const QString &path)
{
    QFile f(path);
    if (f.open(QIODevice::ReadWrite)) {
        const QByteArray zeros(int(f.size()), '\0');
        f.write(zeros);
        f.flush();
        f.close();
    }
    QFile::remove(path);
}

Accounts::Accounts(QObject *parent)
    : QObject(parent), m_lastStep(-1), m_lockMinutes(5), m_backgroundSince(0)
{
    log(QString("%1 %2 started").arg(QCoreApplication::applicationName(), QCoreApplication::applicationVersion()));
    QSettings settings;
    m_lockMinutes = qBound(0, settings.value("lock/minutes", 5).toInt(), 60);
    if (QFile::exists(keyPath())) {
        m_state = "locked";
        log("PIN set, locked");
    } else {
        m_state = "setup";
        if (loadLegacy())
            log(QString("found %1 accounts from 0.1.0, waiting for a PIN to encrypt them").arg(m_accounts.size()));
        else
            log("no PIN yet");
    }
    rebuild();
    connect(&m_timer, SIGNAL(timeout()), this, SLOT(onTick()));
    m_timer.start(1000);
    bb::cascades::Application *app = bb::cascades::Application::instance();
    if (app) {
        connect(app, SIGNAL(thumbnail()), this, SLOT(onBackground()));
        connect(app, SIGNAL(invisible()), this, SLOT(onBackground()));
        connect(app, SIGNAL(asleep()), this, SLOT(onBackground()));
        connect(app, SIGNAL(fullscreen()), this, SLOT(onForeground()));
        connect(app, SIGNAL(awake()), this, SLOT(onForeground()));
    }
}

QString Accounts::keyPath() const { return QDir::homePath() + KeyFileName; }
QString Accounts::dataPath() const { return QDir::homePath() + DataFileName; }
QString Accounts::legacyPath() const { return QDir::homePath() + LegacyFileName; }

int Accounts::secondsLeft() const
{
    return int(30 - nowSeconds() % 30);
}

void Accounts::log(const QString &line)
{
    m_log.prepend(QTime::currentTime().toString("hh:mm:ss") + " " + line);
    while (m_log.size() > 200)
        m_log.removeLast();
    emit logChanged();
}

void Accounts::setState(const QString &state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void Accounts::setLockMinutes(int minutes)
{
    minutes = qBound(0, minutes, 60);
    if (minutes == m_lockMinutes)
        return;
    m_lockMinutes = minutes;
    QSettings().setValue("lock/minutes", minutes);
    log(QString("ask for the PIN after %1 min in the background").arg(minutes));
    emit lockMinutesChanged();
}

// One account per line: issuer \t label \t base32 secret \t digits \t period \t algo
bool Accounts::decode(const std::string &text)
{
    wipeAccounts();
    const QStringList lines = QString::fromUtf8(text.data(), int(text.size())).split('\n', QString::SkipEmptyParts);
    for (int i = 0; i < lines.size(); ++i) {
        const QStringList p = lines.at(i).split('\t');
        if (p.size() != 6)
            continue;
        TotpAccount a;
        a.issuer = toStd(p.at(0));
        a.label = toStd(p.at(1));
        if (!base32Decode(toStd(p.at(2)), &a.secret))
            continue;
        a.digits = p.at(3).toInt();
        a.period = p.at(4).toInt();
        a.algo = TotpAlgo(qBound(0, p.at(5).toInt(), 2));
        if (a.period <= 0)
            continue;
        m_accounts.push_back(a);
    }
    return true;
}

std::string Accounts::encode() const
{
    std::string out;
    for (size_t i = 0; i < m_accounts.size(); ++i) {
        const TotpAccount &a = m_accounts[i];
        QString issuer = toQ(a.issuer), label = toQ(a.label);
        issuer.replace('\t', ' ').replace('\n', ' ');
        label.replace('\t', ' ').replace('\n', ' ');
        out += toStd(issuer) + '\t' + toStd(label) + '\t' + base32Encode(a.secret) + '\t'
               + toStd(QString::number(a.digits)) + '\t' + toStd(QString::number(a.period)) + '\t'
               + toStd(QString::number(int(a.algo))) + '\n';
    }
    return out;
}

bool Accounts::loadLegacy()
{
    std::string text;
    if (!readFile(legacyPath(), &text))
        return false;
    decode(text);
    pinvault::wipe(&text);
    return !m_accounts.empty();
}

bool Accounts::save()
{
    if (m_state != "unlocked" || !m_key.valid) {
        log("not saved: locked");
        return false;
    }
    std::string text = encode(), blob;
    const bool ok = pinvault::seal(m_key, text, &blob) == pinvault::Ok && writeFileAtomic(dataPath(), blob);
    pinvault::wipe(&text);
    if (!ok)
        log("could not save the accounts");
    return ok;
}

void Accounts::wipeAccounts()
{
    for (size_t i = 0; i < m_accounts.size(); ++i)
        pinvault::wipe(&m_accounts[i].secret);
    m_accounts.clear();
}

QString Accounts::checkNewPin(const QString &pin, const QString &repeat) const
{
    if (pin.size() < 4)
        return tr("Use at least 4 characters. 6 or more is safer.");
    if (pin != repeat)
        return tr("The two PINs are not the same.");
    return QString();
}

static unsigned pinIterations()
{
    // About one second on this phone, so each guess at the PIN costs a second.
    return pinvault::calibrateIterations(1000, 50000, 2000000);
}

QString Accounts::setPin(const QString &pin, const QString &repeat)
{
    if (m_state != "setup")
        return tr("A PIN is already set.");
    const QString err = checkNewPin(pin, repeat);
    if (!err.isEmpty())
        return err;
    const unsigned iterations = pinIterations();
    std::string keyFile, p = toStd(pin);
    const pinvault::Result r = pinvault::create(p, iterations, &m_key, &keyFile);
    pinvault::wipe(&p);
    if (r != pinvault::Ok) {
        log("could not create the key");
        return tr("Could not set the PIN. See the log.");
    }
    m_state = "unlocked"; // so save() writes; announced below
    // Data first, then the key file: the key file's presence means "PIN set".
    if (!save() || !writeFileAtomic(keyPath(), keyFile)) {
        QFile::remove(dataPath());
        QFile::remove(keyPath());
        m_key.wipe();
        m_state = "setup";
        return tr("Could not save. See the log.");
    }
    // Check that what was written opens again before removing the old unencrypted file.
    std::string blob, text;
    if (readFile(dataPath(), &blob) && pinvault::open(m_key, blob, &text) == pinvault::Ok) {
        if (QFile::exists(legacyPath())) {
            shredFile(legacyPath());
            log(QString("moved %1 accounts into the encrypted file, removed the old one").arg(m_accounts.size()));
        }
    } else {
        log("check of the encrypted file failed; old file kept");
    }
    pinvault::wipe(&text);
    log(QString("PIN set (%1 iterations)").arg(iterations));
    QSettings().remove("lock/failures");
    QSettings().remove("lock/until");
    emit stateChanged();
    rebuild();
    return QString();
}

QString Accounts::unlock(const QString &pin)
{
    if (m_state != "locked")
        return QString();
    QSettings settings;
    const qint64 now = nowSeconds();
    const qint64 until = settings.value("lock/until", 0).toLongLong();
    if (until > now)
        return tr("Too many wrong PINs. Try again in %1 s.").arg(until - now);
    std::string keyFile;
    if (!readFile(keyPath(), &keyFile))
        return tr("The key file is missing.");
    std::string p = toStd(pin);
    const pinvault::Result r = pinvault::unlock(keyFile, p, &m_key);
    pinvault::wipe(&p);
    if (r == pinvault::WrongPin) {
        const int failures = settings.value("lock/failures", 0).toInt() + 1;
        settings.setValue("lock/failures", failures);
        log(QString("wrong PIN (%1 in a row)").arg(failures));
        if (failures >= 5) {
            // 30 s after the 5th, doubling each time, at most an hour.
            const qint64 wait = qMin<qint64>(3600, qint64(30) << qMin(failures - 5, 7));
            settings.setValue("lock/until", now + wait);
            return tr("Wrong PIN. Wait %1 s before the next try.").arg(wait);
        }
        return tr("Wrong PIN.");
    }
    if (r != pinvault::Ok) {
        log(QString("key file unreadable (%1)").arg(int(r)));
        return tr("The key file is damaged.");
    }
    settings.remove("lock/failures");
    settings.remove("lock/until");
    std::string blob, text;
    if (readFile(dataPath(), &blob)) {
        if (pinvault::open(m_key, blob, &text) != pinvault::Ok) {
            m_key.wipe();
            log("accounts file damaged");
            return tr("The accounts file is damaged.");
        }
        decode(text);
        pinvault::wipe(&text);
    } else {
        wipeAccounts();
    }
    log(QString("unlocked, %1 accounts").arg(m_accounts.size()));
    setState("unlocked");
    m_lastStep = -1;
    rebuild();
    return QString();
}

QString Accounts::changePin(const QString &oldPin, const QString &pin, const QString &repeat)
{
    if (m_state != "unlocked")
        return tr("Unlock first.");
    const QString err = checkNewPin(pin, repeat);
    if (!err.isEmpty())
        return err;
    std::string keyFile;
    if (!readFile(keyPath(), &keyFile))
        return tr("The key file is missing.");
    pinvault::DataKey check;
    std::string p = toStd(oldPin);
    const pinvault::Result r = pinvault::unlock(keyFile, p, &check);
    pinvault::wipe(&p);
    if (r != pinvault::Ok) {
        log("change PIN: current PIN wrong");
        return tr("The current PIN is wrong.");
    }
    const unsigned iterations = pinIterations();
    std::string newKeyFile;
    p = toStd(pin);
    const pinvault::Result w = pinvault::rewrap(m_key, p, iterations, &newKeyFile);
    pinvault::wipe(&p);
    if (w != pinvault::Ok || !writeFileAtomic(keyPath(), newKeyFile)) {
        log("change PIN: could not save");
        return tr("Could not save the new PIN. The old one still works.");
    }
    log(QString("PIN changed (%1 iterations)").arg(iterations));
    return QString();
}

void Accounts::lock()
{
    if (m_state != "unlocked")
        return;
    wipeAccounts();
    m_key.wipe();
    setState("locked");
    rebuild();
    log("locked");
}

void Accounts::eraseAll()
{
    wipeAccounts();
    m_key.wipe();
    QFile::remove(keyPath());
    QFile::remove(dataPath());
    if (QFile::exists(legacyPath()))
        shredFile(legacyPath());
    QSettings settings;
    settings.remove("lock/failures");
    settings.remove("lock/until");
    log("all accounts erased, PIN removed");
    setState("setup");
    rebuild();
}

void Accounts::onBackground()
{
    if (m_backgroundSince == 0) {
        m_backgroundSince = nowSeconds();
        emit inBackgroundChanged();
    }
    if (m_lockMinutes == 0)
        lock();
}

void Accounts::onForeground()
{
    if (m_backgroundSince == 0)
        return;
    if (nowSeconds() - m_backgroundSince >= qint64(m_lockMinutes) * 60)
        lock();
    m_backgroundSince = 0;
    emit inBackgroundChanged();
}

static QString groupCode(const QString &code)
{
    if (code.size() == 6)
        return code.left(3) + " " + code.mid(3);
    if (code.size() == 8)
        return code.left(4) + " " + code.mid(4);
    return code;
}

void Accounts::rebuild()
{
    const qint64 now = nowSeconds();
    m_items.clear();
    for (size_t i = 0; i < m_accounts.size(); ++i) {
        const TotpAccount &a = m_accounts[i];
        QVariantMap item;
        const QString issuer = toQ(a.issuer), label = toQ(a.label);
        item["title"] = issuer.isEmpty() ? label : issuer;
        item["subtitle"] = issuer.isEmpty() ? QString() : label;
        item["code"] = groupCode(toQ(totp(a, now)));
        item["period"] = a.period;
        item["left"] = int(a.period - now % a.period);
        m_items << item;
    }
    emit codesChanged();
}

void Accounts::onTick()
{
    // Codes change at period boundaries; rebuild when any account's step changes
    // (checked with the shortest period in use) and otherwise only tick.
    const qint64 now = nowSeconds();
    if (m_backgroundSince != 0 && m_state == "unlocked" && now - m_backgroundSince >= qint64(m_lockMinutes) * 60)
        lock(); // drop the keys from memory even if the app stays minimised
    qint64 step = now / 30;
    for (size_t i = 0; i < m_accounts.size(); ++i)
        if (m_accounts[i].period != 30)
            step = now; // unusual periods: rebuild every second
    if (step != m_lastStep) {
        m_lastStep = step;
        rebuild();
    }
    emit tick();
}

QString Accounts::addUri(const QString &uri)
{
    if (m_state != "unlocked")
        return tr("Unlock first.");
    TotpAccount a;
    const std::string err = parseOtpauth(toStd(uri.trimmed()), &a);
    if (!err.empty()) {
        log("scan/paste refused: " + toQ(err));
        return toQ(err);
    }
    m_accounts.push_back(a);
    save();
    rebuild();
    log(QString("account added (%1 total)").arg(m_accounts.size()));
    return QString();
}

QString Accounts::addManual(const QString &issuer, const QString &label, const QString &secret,
                            int digits, int period, int algo)
{
    if (m_state != "unlocked")
        return tr("Unlock first.");
    TotpAccount a;
    if (!base32Decode(toStd(secret), &a.secret))
        return tr("The key should contain only the letters A–Z and the digits 2–7.");
    if (a.secret.size() < 10)
        return tr("The key is too short. Check that you typed all of it.");
    if (label.trimmed().isEmpty() && issuer.trimmed().isEmpty())
        return tr("Give the account a name.");
    a.issuer = toStd(issuer.trimmed());
    a.label = toStd(label.trimmed());
    a.digits = digits;
    a.period = period;
    a.algo = TotpAlgo(qBound(0, algo, 2));
    m_accounts.push_back(a);
    save();
    rebuild();
    log(QString("account added by hand (%1 total)").arg(m_accounts.size()));
    return QString();
}

void Accounts::remove(int index)
{
    if (index < 0 || index >= int(m_accounts.size()))
        return;
    // Overwrite the key bytes before letting go of them.
    std::string &s = m_accounts[size_t(index)].secret;
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = 0;
    m_accounts.erase(m_accounts.begin() + index);
    save();
    rebuild();
    log(QString("account removed (%1 left)").arg(m_accounts.size()));
}

void Accounts::rename(int index, const QString &issuer, const QString &label)
{
    if (index < 0 || index >= int(m_accounts.size()))
        return;
    m_accounts[size_t(index)].issuer = toStd(issuer.trimmed());
    m_accounts[size_t(index)].label = toStd(label.trimmed());
    save();
    rebuild();
}

void Accounts::move(int index, int delta)
{
    const int to = index + delta;
    if (index < 0 || to < 0 || index >= int(m_accounts.size()) || to >= int(m_accounts.size()))
        return;
    std::swap(m_accounts[size_t(index)], m_accounts[size_t(to)]);
    save();
    rebuild();
}

bool Accounts::copyCode(int index)
{
    if (index < 0 || index >= int(m_accounts.size()))
        return false;
    const QString code = toQ(totp(m_accounts[size_t(index)], nowSeconds()));
    bb::system::Clipboard clipboard;
    clipboard.clear();
    const bool ok = clipboard.insert("text/plain", code.toUtf8());
    m_copied = code;
    QTimer::singleShot(60000, this, SLOT(clearClipboard()));
    return ok;
}

void Accounts::clearClipboard()
{
    bb::system::Clipboard clipboard;
    if (!m_copied.isEmpty() && QString::fromUtf8(clipboard.value("text/plain")) == m_copied)
        clipboard.clear();
    m_copied.clear();
}

bool Accounts::copyLog()
{
    bb::system::Clipboard clipboard;
    clipboard.clear();
    return clipboard.insert("text/plain", logText().toUtf8());
}
