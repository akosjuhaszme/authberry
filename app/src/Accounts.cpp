// SPDX-License-Identifier: MIT
#include "Accounts.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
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

Accounts::Accounts(QObject *parent)
    : QObject(parent), m_lastStep(-1)
{
    log(QString("%1 %2 started").arg(QCoreApplication::applicationName(), QCoreApplication::applicationVersion()));
    load();
    rebuild();
    connect(&m_timer, SIGNAL(timeout()), this, SLOT(onTick()));
    m_timer.start(1000);
}

QString Accounts::storePath() const
{
    return QDir::homePath() + "/accounts.txt";
}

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

// One account per line: issuer \t label \t base32 secret \t digits \t period \t algo
void Accounts::load()
{
    m_accounts.clear();
    QFile f(storePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    QTextStream in(&f);
    in.setCodec("UTF-8");
    while (!in.atEnd()) {
        const QStringList p = in.readLine().split('\t');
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
        m_accounts.push_back(a);
    }
    log(QString("loaded %1 accounts").arg(m_accounts.size()));
}

void Accounts::save()
{
    const QString path = storePath();
    QFile f(path + ".new");
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        log("could not save the accounts");
        return;
    }
    chmod(QFile::encodeName(f.fileName()).constData(), 0600);
    QTextStream out(&f);
    out.setCodec("UTF-8");
    for (size_t i = 0; i < m_accounts.size(); ++i) {
        const TotpAccount &a = m_accounts[i];
        QString issuer = toQ(a.issuer), label = toQ(a.label);
        issuer.replace('\t', ' ').replace('\n', ' ');
        label.replace('\t', ' ').replace('\n', ' ');
        out << issuer << '\t' << label << '\t' << toQ(base32Encode(a.secret)) << '\t'
            << a.digits << '\t' << a.period << '\t' << int(a.algo) << '\n';
    }
    out.flush();
    f.close();
    QFile::remove(path);
    QFile::rename(path + ".new", path);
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
