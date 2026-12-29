// SPDX-License-Identifier: MIT
#include "Accounts.h"
#include "Backup.h"
#include "Migration.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QtCore/QtConcurrentRun>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <bb/cascades/Application>
#include <bb/cascades/Invocation>
#include <bb/cascades/InvokeQuery>
#include <QTextStream>
#include <QUrl>
#include <bb/system/Clipboard>
#include <bb/system/InvokeManager>
#include <bb/system/InvokeRequest>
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
    const bool ok = f.write(data.data(), qint64(data.size())) == qint64(data.size()) && f.flush()
                    && fsync(f.handle()) == 0;
    f.close();
    // rename() replaces the old file in one step, so there is always a complete one.
    // (QFile::rename() refuses to replace, and deleting first would leave a gap.)
    if (!ok || ::rename(QFile::encodeName(path + ".new").constData(), QFile::encodeName(path).constData()) != 0) {
        QFile::remove(path + ".new");
        return false;
    }
    return true;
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
    : QObject(parent), m_lastStep(-1), m_invoke(new bb::system::InvokeManager(this)), m_lockMinutes(5), m_backgroundSince(0), m_pinJob(0)
{
    // The request that started the app arrives here too, once the event loop runs.
    connect(m_invoke, SIGNAL(invoked(const bb::system::InvokeRequest &)),
            this, SLOT(onInvoked(const bb::system::InvokeRequest &)));
    connect(&m_pinWatcher, SIGNAL(finished()), this, SLOT(onPinJobDone()));
    resetImport();
    log(QString("%1 %2 started").arg(QCoreApplication::applicationName(), QCoreApplication::applicationVersion()));
    QSettings settings;
    m_lockMinutes = qBound(0, settings.value("lock/minutes", 5).toInt(), 60);
    const QStringList notes = settings.value("notes").toStringList();
    for (int i = 0; i < notes.size(); ++i)
        log("earlier: " + notes.at(i));
    if (QFile::exists(keyPath())) {
        m_state = "locked";
        log("PIN set, locked");
    } else {
        m_state = "setup";
        const int lines = loadLegacy(&m_accounts);
        if (lines >= 0)
            note(QString("0.1.0 file found: %1 lines, %2 accounts read; waiting for a PIN").arg(lines).arg(m_accounts.size()));
        else
            log("no PIN yet, no 0.1.0 file");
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
void Accounts::decode(const std::string &text, std::vector<TotpAccount> *out)
{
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
        out->push_back(a);
    }
}

void Accounts::note(const QString &line)
{
    log(line);
    QSettings settings;
    QStringList notes = settings.value("notes").toStringList();
    notes.append(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm ") + line);
    while (notes.size() > 20)
        notes.removeFirst();
    settings.setValue("notes", notes);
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

int Accounts::loadLegacy(std::vector<TotpAccount> *out)
{
    std::string text;
    if (!readFile(legacyPath(), &text))
        return -1;
    int lines = 0;
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] == '\n' && i > 0 && text[i - 1] != '\n')
            ++lines;
    if (!text.empty() && text[text.size() - 1] != '\n')
        ++lines;
    decode(text, out);
    pinvault::wipe(&text);
    return lines;
}

// Accounts left in the 0.1.0 file (e.g. the app was closed while the PIN was being set):
// add them to the encrypted list, then remove the old file once that is saved.
void Accounts::mergeLegacy()
{
    if (!QFile::exists(legacyPath()))
        return;
    std::vector<TotpAccount> old;
    const int lines = loadLegacy(&old);
    int added = 0;
    for (size_t i = 0; i < old.size(); ++i) {
        bool have = false;
        for (size_t j = 0; j < m_accounts.size() && !have; ++j)
            have = m_accounts[j].secret == old[i].secret;
        if (!have) {
            m_accounts.push_back(old[i]);
            ++added;
        } else {
            pinvault::wipe(&old[i].secret);
        }
    }
    if (int(old.size()) < lines) {
        note(QString("0.1.0 file: only %1 of %2 lines readable, old file kept").arg(old.size()).arg(lines));
        if (added)
            save();
        return;
    }
    if (added == 0 || save()) {
        shredFile(legacyPath());
        note(QString("0.1.0 file: %1 accounts added after unlock, old file removed").arg(added));
    }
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

// ---- PIN work: the key stretching takes about a second, so it runs on a worker thread ----

struct PinJob {
    enum Kind { Set, Unlock, Change, Backup, Restore } kind;
    std::string pin, newPin, keyFile, newKeyFile;
    pinvault::DataKey key;
    unsigned iterations;
    pinvault::Result result;
    bool rewrapFailed;
    // Backup and Restore: `pin` is the backup password.
    QString path;
    std::vector<TotpAccount> accounts;
    backup::Result backupResult;
    bool fileFailed; // could not write, read or read back the file
    PinJob() : kind(Set), iterations(0), result(pinvault::Failed), rewrapFailed(false),
               backupResult(backup::Failed), fileFailed(false) {}
    ~PinJob() { pinvault::wipe(&pin); pinvault::wipe(&newPin); backup::wipe(&accounts); }
};

static bool readBackupFile(const QString &path, std::string *out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    // One byte more than allowed, so that a file that is too big is still noticed.
    const QByteArray b = f.read(qint64(backup::MaxFileSize) + 1);
    out->assign(b.constData(), size_t(b.size()));
    return f.error() == QFile::NoError;
}

static void runBackup(PinJob *job)
{
    std::string file;
    // The file leaves the phone, so a guess at its password costs more than one at the PIN.
    job->iterations = pinvault::calibrateIterations(2000, 200000, 5000000);
    job->backupResult = backup::seal(job->accounts, job->pin, job->iterations, &file);
    if (job->backupResult != backup::Ok)
        return;
    if (QFile::exists(job->path)) { // never write over an older backup
        job->fileFailed = true;
        return;
    }
    QFile f(job->path);
    bool ok = f.open(QIODevice::WriteOnly);
    if (!ok) {
        job->fileFailed = true;
        return;
    }
    ok = f.write(file.data(), qint64(file.size())) == qint64(file.size()) && f.flush();
    f.close();
    // Only say "saved" once the file on the disk opens with the password and holds every account.
    std::string back;
    std::vector<TotpAccount> check;
    ok = ok && readBackupFile(job->path, &back) && backup::open(back, job->pin, &check) == backup::Ok
         && backup::same(check, job->accounts);
    backup::wipe(&check);
    if (!ok) {
        QFile::remove(job->path);
        job->fileFailed = true;
    }
}

static void runRestore(PinJob *job)
{
    std::string file;
    if (!readBackupFile(job->path, &file)) {
        job->fileFailed = true;
        return;
    }
    job->backupResult = backup::open(file, job->pin, &job->accounts);
}

static void runPinJob(PinJob *job)
{
    switch (job->kind) {
    case PinJob::Set:
        job->iterations = pinIterations();
        job->result = pinvault::create(job->pin, job->iterations, &job->key, &job->newKeyFile);
        break;
    case PinJob::Unlock:
        job->result = pinvault::unlock(job->keyFile, job->pin, &job->key);
        break;
    case PinJob::Change: {
        pinvault::DataKey check;
        job->result = pinvault::unlock(job->keyFile, job->pin, &check);
        if (job->result == pinvault::Ok) {
            job->iterations = pinIterations();
            if (pinvault::rewrap(job->key, job->newPin, job->iterations, &job->newKeyFile) != pinvault::Ok)
                job->rewrapFailed = true;
        }
        break;
    }
    case PinJob::Backup:
        runBackup(job);
        break;
    case PinJob::Restore:
        runRestore(job);
        break;
    }
    pinvault::wipe(&job->pin);
    pinvault::wipe(&job->newPin);
}

bool Accounts::startPinJob(PinJob *job)
{
    if (m_pinJob) {
        delete job;
        return false;
    }
    m_pinJob = job;
    emit pinBusyChanged();
    m_pinWatcher.setFuture(QtConcurrent::run(runPinJob, job));
    return true;
}

void Accounts::onPinJobDone()
{
    PinJob *job = m_pinJob;
    m_pinJob = 0;
    emit pinBusyChanged();
    if (!job)
        return;
    if (job->kind == PinJob::Backup || job->kind == PinJob::Restore) {
        if (job->kind == PinJob::Backup)
            finishBackup(job);
        else
            finishRestore(job);
        delete job;
        return;
    }
    QString err;
    if (job->kind == PinJob::Set)
        err = finishSetPin(job);
    else if (job->kind == PinJob::Unlock)
        err = finishUnlock(job);
    else
        err = finishChangePin(job);
    delete job;
    emit pinDone(err);
}

QString Accounts::setPin(const QString &pin, const QString &repeat)
{
    if (m_state != "setup")
        return tr("A PIN is already set.");
    const QString err = checkNewPin(pin, repeat);
    if (!err.isEmpty())
        return err;
    PinJob *job = new PinJob;
    job->kind = PinJob::Set;
    job->pin = toStd(pin);
    return startPinJob(job) ? QString() : tr("Please wait…");
}

QString Accounts::finishSetPin(PinJob *job)
{
    if (m_state != "setup")
        return QString();
    if (job->result != pinvault::Ok) {
        log("could not create the key");
        return tr("Could not set the PIN. See the log.");
    }
    memcpy(m_key.bytes, job->key.bytes, pinvault::KeySize);
    m_key.valid = true;
    const unsigned iterations = job->iterations;
    const std::string &keyFile = job->newKeyFile;
    m_state = "unlocked"; // so save() writes; announced below
    // Data first, then the key file: the key file's presence means "PIN set".
    if (!save() || !writeFileAtomic(keyPath(), keyFile)) {
        QFile::remove(dataPath());
        QFile::remove(keyPath());
        m_key.wipe();
        m_state = "setup";
        return tr("Could not save. See the log.");
    }
    // Check that what was written opens again, with every account, before removing the
    // old unencrypted file. If anything doesn't match, the old file stays (mergeLegacy()
    // picks it up after the next unlock).
    std::string blob, text;
    std::vector<TotpAccount> check;
    if (readFile(dataPath(), &blob) && pinvault::open(m_key, blob, &text) == pinvault::Ok)
        decode(text, &check);
    pinvault::wipe(&text);
    bool same = check.size() == m_accounts.size();
    for (size_t i = 0; same && i < check.size(); ++i)
        same = check[i].secret == m_accounts[i].secret;
    for (size_t i = 0; i < check.size(); ++i)
        pinvault::wipe(&check[i].secret);
    if (QFile::exists(legacyPath())) {
        std::vector<TotpAccount> old;
        const int lines = loadLegacy(&old);
        const bool complete = same && int(old.size()) == lines && old.size() <= m_accounts.size();
        for (size_t i = 0; i < old.size(); ++i)
            pinvault::wipe(&old[i].secret);
        if (complete) {
            shredFile(legacyPath());
            note(QString("PIN set: %1 accounts saved encrypted and checked, 0.1.0 file removed").arg(m_accounts.size()));
        } else {
            note(QString("PIN set: %1 accounts saved, check found a difference (0.1.0 file: %2 lines), old file kept")
                     .arg(m_accounts.size()).arg(lines));
        }
    } else {
        note(QString("PIN set: %1 accounts saved encrypted%2").arg(m_accounts.size()).arg(same ? "" : ", CHECK FAILED"));
    }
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
    PinJob *job = new PinJob;
    job->kind = PinJob::Unlock;
    if (!readFile(keyPath(), &job->keyFile)) {
        delete job;
        return tr("The key file is missing.");
    }
    job->pin = toStd(pin);
    return startPinJob(job) ? QString() : tr("Please wait…");
}

QString Accounts::finishUnlock(PinJob *job)
{
    if (m_state != "locked")
        return QString();
    QSettings settings;
    const qint64 now = nowSeconds();
    const pinvault::Result r = job->result;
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
    memcpy(m_key.bytes, job->key.bytes, pinvault::KeySize);
    m_key.valid = true;
    settings.remove("lock/failures");
    settings.remove("lock/until");
    std::string blob, text;
    if (readFile(dataPath(), &blob)) {
        if (pinvault::open(m_key, blob, &text) != pinvault::Ok) {
            m_key.wipe();
            log("accounts file damaged");
            return tr("The accounts file is damaged.");
        }
        wipeAccounts();
        decode(text, &m_accounts);
        pinvault::wipe(&text);
    } else {
        wipeAccounts();
    }
    log(QString("unlocked, %1 accounts").arg(m_accounts.size()));
    setState("unlocked");
    mergeLegacy();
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
    PinJob *job = new PinJob;
    job->kind = PinJob::Change;
    if (!readFile(keyPath(), &job->keyFile)) {
        delete job;
        return tr("The key file is missing.");
    }
    memcpy(job->key.bytes, m_key.bytes, pinvault::KeySize);
    job->key.valid = m_key.valid;
    job->pin = toStd(oldPin);
    job->newPin = toStd(pin);
    return startPinJob(job) ? QString() : tr("Please wait…");
}

QString Accounts::finishChangePin(PinJob *job)
{
    if (job->result != pinvault::Ok) {
        log("change PIN: current PIN wrong");
        return tr("The current PIN is wrong.");
    }
    if (job->rewrapFailed || !writeFileAtomic(keyPath(), job->newKeyFile)) {
        log("change PIN: could not save");
        return tr("Could not save the new PIN. The old one still works.");
    }
    log(QString("PIN changed (%1 iterations)").arg(job->iterations));
    return QString();
}

// ---- Backup file ----

// The same characters can be typed as different code points; use one form on every phone.
static std::string passwordBytes(const QString &password)
{
    return toStd(password.normalized(QString::NormalizationForm_C));
}

// BB10 apps see the shared storage as ./shared (needs access_shared).
static QString backupDir()
{
    return QDir::currentPath() + "/shared/documents/AuthBerry";
}

QString Accounts::saveBackup(const QString &password, const QString &repeat)
{
    if (m_state != "unlocked")
        return tr("Unlock first.");
    if (m_accounts.empty())
        return tr("There are no accounts to back up yet.");
    if (password.size() < int(backup::MinPasswordLength))
        return tr("Use at least %1 characters.").arg(int(backup::MinPasswordLength));
    if (password != repeat)
        return tr("The two passwords are not the same.");
    if (m_pinJob)
        return tr("Please wait…");
    if (!QDir().mkpath(backupDir()))
        return tr("The Documents folder is not accessible. Allow \"Shared Files\" for AuthBerry in the phone's Settings > Security and Privacy > Application Permissions.");
    PinJob *job = new PinJob;
    job->kind = PinJob::Backup;
    job->pin = passwordBytes(password);
    job->accounts = m_accounts;
    job->path = backupDir() + "/AuthBerry-backup-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".abk";
    startPinJob(job);
    return QString();
}

void Accounts::finishBackup(PinJob *job)
{
    if (job->fileFailed || job->backupResult != backup::Ok) {
        log(QString("backup failed (%1)").arg(job->fileFailed ? "file" : "encryption"));
        emit backupDone(false, tr("Could not save the backup. Is there enough free space?"), QString());
        return;
    }
    const int count = int(job->accounts.size());
    QSettings settings;
    settings.setValue("backup/time", QDateTime::currentDateTime());
    settings.setValue("backup/count", count);
    note(QString("backup saved and checked: %1 accounts (%2 iterations)").arg(count).arg(job->iterations));
    emit backupDone(true, tr("%1 accounts saved to Documents/AuthBerry/%2. The file was opened again to check it. Now copy it to another place: on this phone alone it does not help if the phone is lost.")
                              .arg(count).arg(QFileInfo(job->path).fileName()), job->path);
}

QString Accounts::restoreBackup(const QString &path, const QString &password)
{
    if (m_state != "unlocked")
        return tr("Unlock first.");
    if (path.isEmpty())
        return tr("Choose a backup file first.");
    if (password.isEmpty())
        return tr("Enter the backup's password.");
    if (m_pinJob)
        return tr("Please wait…");
    PinJob *job = new PinJob;
    job->kind = PinJob::Restore;
    job->path = path.startsWith("file://") ? QUrl(path).toLocalFile() : path;
    job->pin = passwordBytes(password);
    startPinJob(job);
    return QString();
}

void Accounts::finishRestore(PinJob *job)
{
    QString err;
    if (job->fileFailed)
        err = tr("The file could not be read.");
    else if (job->backupResult == backup::WrongPassword)
        err = tr("Wrong password.");
    else if (job->backupResult == backup::NotABackup)
        err = tr("This is not an AuthBerry backup.");
    else if (job->backupResult == backup::Damaged)
        err = tr("The backup file is damaged. Try another copy of it.");
    else if (job->backupResult == backup::TooNew)
        err = tr("This backup was made by a newer AuthBerry. Update the app first.");
    else if (job->backupResult != backup::Ok)
        err = tr("Could not open the backup.");
    else if (m_state != "unlocked")
        err = tr("AuthBerry was locked in the meantime. Try again.");
    if (!err.isEmpty()) {
        log(QString("restore refused (%1)").arg(job->fileFailed ? -1 : int(job->backupResult)));
        emit backupDone(false, err + " " + tr("Nothing was changed."), QString());
        return;
    }
    std::vector<TotpAccount> before = m_accounts;
    const backup::MergeCount c = backup::merge(job->accounts, &m_accounts);
    if (c.added > 0 && !save()) {
        m_accounts.swap(before);
        backup::wipe(&before);
        rebuild();
        emit backupDone(false, tr("Could not save the accounts. Nothing was changed."), QString());
        return;
    }
    backup::wipe(&before);
    rebuild();
    note(QString("backup restored: %1 added, %2 already here (%3 total)").arg(c.added).arg(c.already).arg(m_accounts.size()));
    QString text = tr("%1 accounts added, %2 were already here.").arg(c.added).arg(c.already);
    if (c.renamed > 0)
        text += " " + tr("%1 have the same name as an account here but another key; they are marked \"(from backup)\". Try which one the site accepts before you remove the other.").arg(c.renamed);
    emit backupDone(true, text, QString());
}

QString Accounts::newestBackup() const
{
    // The names hold the date, so the last name is the newest.
    const QDir dir(backupDir());
    const QStringList files = dir.entryList(QStringList() << "*.abk", QDir::Files, QDir::Name | QDir::Reversed);
    return files.isEmpty() ? QString() : dir.absoluteFilePath(files.first());
}

QString Accounts::lastBackup() const
{
    const QSettings settings;
    const QDateTime when = settings.value("backup/time").toDateTime();
    if (!when.isValid())
        return tr("No backup made on this phone yet.");
    return tr("Last backup: %1, %2 accounts (%3 in the app now).")
        .arg(when.toString("yyyy-MM-dd hh:mm")).arg(settings.value("backup/count").toInt()).arg(m_accounts.size());
}

void Accounts::shareBackup(const QString &path)
{
    // Other apps need the real path, not this app's own ./shared link.
    const QString real = QFileInfo(path).canonicalFilePath();
    if (real.isEmpty())
        return;
    bb::cascades::Invocation *share = bb::cascades::Invocation::create(
        bb::cascades::InvokeQuery::create().parent(this).mimeType("application/octet-stream").uri(QUrl::fromLocalFile(real)));
    share->setParent(this);
    connect(share, SIGNAL(armed()), this, SLOT(onShareArmed()));
    connect(share, SIGNAL(finished()), share, SLOT(deleteLater()));
}

void Accounts::onShareArmed()
{
    bb::cascades::Invocation *share = qobject_cast<bb::cascades::Invocation *>(sender());
    if (share)
        share->trigger("bb.action.SHARE");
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

static QVariantMap scanAnswer(bool done, bool error, const QString &text)
{
    QVariantMap m;
    m["done"] = done;
    m["error"] = error;
    m["text"] = text;
    return m;
}

QVariantMap Accounts::addScanned(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (migration::isMigration(toStd(trimmed)))
        return importPart(toStd(trimmed));
    const QString err = addUri(trimmed);
    return scanAnswer(err.isEmpty(), !err.isEmpty(), err);
}

void Accounts::resetImport()
{
    m_importBatch = 0;
    m_importSeen.clear();
    m_importAdded = m_importAlready = m_importRenamed = m_importUnsupported = 0;
}

QVariantMap Accounts::importPart(const std::string &uri)
{
    if (m_state != "unlocked")
        return scanAnswer(false, true, tr("Unlock first."));
    migration::Payload p;
    const std::string err = migration::parse(uri, &p);
    if (!err.empty()) {
        log("import refused: " + toQ(err));
        return scanAnswer(false, true, toQ(err));
    }
    if (!m_importSeen.isEmpty() && p.batchId != m_importBatch)
        resetImport(); // a new export
    m_importBatch = p.batchId;
    // The camera reports the same code again and again while it is in view.
    if (!m_importSeen.contains(p.index)) {
        std::vector<TotpAccount> before = m_accounts;
        const backup::MergeCount c = backup::merge(p.accounts, &m_accounts, "(imported)");
        if (c.added > 0 && !save()) {
            m_accounts.swap(before);
            backup::wipe(&before);
            backup::wipe(&p.accounts);
            return scanAnswer(false, true, tr("Could not save the accounts. Nothing was added from this QR code."));
        }
        backup::wipe(&before);
        m_importSeen.insert(p.index);
        m_importAdded += c.added;
        m_importAlready += c.already;
        m_importRenamed += c.renamed;
        m_importUnsupported += p.unsupported;
        rebuild();
        note(QString("import: QR code %1 of %2: %3 added, %4 already here, %5 not supported (%6 total)")
             .arg(p.index + 1).arg(p.count).arg(c.added).arg(c.already).arg(p.unsupported).arg(m_accounts.size()));
    }
    backup::wipe(&p.accounts);
    if (m_importSeen.size() < p.count)
        return scanAnswer(false, false, tr("%1 of %2 QR codes read, %3 accounts added so far. Tap Next in Google Authenticator and scan the next one.")
                          .arg(m_importSeen.size()).arg(p.count).arg(m_importAdded));
    QString text = tr("%1 accounts added, %2 were already here.").arg(m_importAdded).arg(m_importAlready);
    if (m_importRenamed > 0)
        text += "\n\n" + tr("%1 have the same name as an account here but another key; they are marked \"(imported)\".").arg(m_importRenamed);
    if (m_importUnsupported > 0)
        text += "\n\n" + tr("%1 could not be added, because AuthBerry only knows time-based codes. Keep those in Google Authenticator.").arg(m_importUnsupported);
    text += "\n\n" + tr("Before you remove anything from Google Authenticator, check that both apps show the same codes.");
    resetImport();
    return scanAnswer(true, false, text);
}

void Accounts::onInvoked(const bb::system::InvokeRequest &request)
{
    const QByteArray uri = request.uri().toEncoded();
    const QByteArray data = request.data();
    dropOffer();
    m_offer = findOtpauth(std::string(uri.constData(), size_t(uri.size())));
    if (m_offer.empty())
        m_offer = findOtpauth(std::string(data.constData(), size_t(data.size())));
    log(m_offer.empty() ? "from another app: no otpauth link in it" : "from another app: otpauth link received");
    if (m_offer.empty())
        emit offerRefused(tr("There was no two-step verification link in what the other app sent."));
    else
        emit offered();
}

QString Accounts::offerName()
{
    if (m_state != "unlocked" || m_offer.empty())
        return QString();
    TotpAccount a;
    const std::string err = parseOtpauth(m_offer, &a);
    if (!err.empty()) {
        dropOffer();
        log("from another app: refused: " + toQ(err));
        emit offerRefused(toQ(err));
        return QString();
    }
    a.secret.assign(a.secret.size(), '\0');
    if (a.issuer.empty() && a.label.empty())
        return tr("(no name)");
    return toQ(a.issuer.empty() ? a.label : a.label.empty() ? a.issuer : a.issuer + " (" + a.label + ")");
}

QString Accounts::acceptOffer()
{
    if (m_state != "unlocked")
        return tr("Unlock first."); // the offer stays and comes back after the PIN
    const QString err = addUri(toQ(m_offer));
    dropOffer();
    return err;
}

void Accounts::dropOffer()
{
    m_offer.assign(m_offer.size(), '\0');
    m_offer.clear();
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
    note(QString("account removed (%1 left)").arg(m_accounts.size()));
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
