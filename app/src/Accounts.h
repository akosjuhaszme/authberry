// SPDX-License-Identifier: MIT
#ifndef ACCOUNTS_H
#define ACCOUNTS_H

#include "PinVault.h"
#include "Totp.h"

#include <QFutureWatcher>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <vector>

namespace bb { namespace system { class InvokeManager; class InvokeRequest; } }

// The list of accounts and their current codes. Secrets stay in the app's own
// data folder on the phone; they never go to the log, the clipboard or the network.
struct PinJob;

class Accounts : public QObject
{
    Q_OBJECT
    // [{ title, subtitle, code, period, left }] for the list
    Q_PROPERTY(QVariantList items READ items NOTIFY codesChanged)
    // Seconds until the 30-second codes change.
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY tick)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
    // "setup" (no PIN yet), "locked" or "unlocked"
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    // Minutes the app may stay in the background before it asks for the PIN again (0 = at once).
    Q_PROPERTY(int lockMinutes READ lockMinutes WRITE setLockMinutes NOTIFY lockMinutesChanged)
    // True while the app is minimised (the cover then hides the codes).
    Q_PROPERTY(bool inBackground READ inBackground NOTIFY inBackgroundChanged)
    // A PIN check is running (about a second); its result comes with pinDone().
    Q_PROPERTY(bool pinBusy READ pinBusy NOTIFY pinBusyChanged)
public:
    explicit Accounts(QObject *parent = 0);

    QVariantList items() const { return m_items; }
    int secondsLeft() const;
    QString logText() const { return m_log.join("\n"); }
    QString state() const { return m_state; }
    int lockMinutes() const { return m_lockMinutes; }
    void setLockMinutes(int minutes);
    bool inBackground() const { return m_backgroundSince != 0; }
    bool pinBusy() const { return m_pinJob != 0; }

    // PIN handling. Each returns an error text at once, or "" when the check has started;
    // pinDone(error) follows ("" = success).
    Q_INVOKABLE QString setPin(const QString &pin, const QString &repeat);
    Q_INVOKABLE QString unlock(const QString &pin);
    Q_INVOKABLE QString changePin(const QString &oldPin, const QString &pin, const QString &repeat);
    Q_INVOKABLE void lock();
    // Forgotten PIN: delete every account and start again.
    Q_INVOKABLE void eraseAll();

    // Encrypted backup file in Documents/AuthBerry, with a password of its own. Like the PIN
    // calls: an error text at once, or "" and then backupDone().
    Q_INVOKABLE QString saveBackup(const QString &password, const QString &repeat);
    // Adds the accounts that are missing here; never changes or removes one.
    Q_INVOKABLE QString restoreBackup(const QString &path, const QString &password);
    Q_INVOKABLE QString newestBackup() const; // full path, "" if there is none
    Q_INVOKABLE void shareBackup(const QString &path);
    Q_INVOKABLE QString lastBackup() const; // text for the backup page

    // Returns "" or an error text to show.
    Q_INVOKABLE QString addUri(const QString &uri);
    // What the camera read or the user pasted: one account, or an export of Google
    // Authenticator, which may be spread over several QR codes.
    // { done: nothing more to scan, error: bool, text: to show ("" = nothing to say) }
    Q_INVOKABLE QVariantMap addScanned(const QString &text);
    // Forget which parts of an export were read (a scan or paste page was opened).
    Q_INVOKABLE void resetImport();
    // An otpauth:// link that another app opened or shared. It waits until the app is
    // unlocked, and is only added when the user says so.
    // offerName(): the account's name, "" if nothing waits (or the app is locked).
    Q_INVOKABLE QString offerName();
    Q_INVOKABLE QString acceptOffer(); // like addUri()
    Q_INVOKABLE void dropOffer();
    Q_INVOKABLE QString addManual(const QString &issuer, const QString &label, const QString &secret,
                                  int digits, int period, int algo);
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void rename(int index, const QString &issuer, const QString &label);
    Q_INVOKABLE void move(int index, int delta);
    // Copies the current code (not the secret). Cleared again after 60 s if unchanged.
    Q_INVOKABLE bool copyCode(int index);
    Q_INVOKABLE bool copyLog();

signals:
    void codesChanged();
    void tick();
    void logChanged();
    void stateChanged();
    void lockMinutesChanged();
    void inBackgroundChanged();
    void pinBusyChanged();
    void pinDone(const QString &error);
    // path: the new file after saveBackup(), otherwise "".
    void backupDone(bool ok, const QString &text, const QString &path);
    void offered();
    void offerRefused(const QString &error);

private slots:
    void onTick();
    void clearClipboard();
    void onBackground();
    void onForeground();
    void onPinJobDone();
    void onShareArmed();
    void onInvoked(const bb::system::InvokeRequest &request);

private:
    int loadLegacy(std::vector<TotpAccount> *out); // returns the number of non-empty lines
    static void decode(const std::string &text, std::vector<TotpAccount> *out);
    void mergeLegacy();
    void note(const QString &line); // log line that is also kept across restarts
    std::string encode() const;
    QVariantMap importPart(const std::string &uri);
    bool save();
    void wipeAccounts();
    void setState(const QString &state);
    QString checkNewPin(const QString &pin, const QString &repeat) const;
    QString keyPath() const;
    QString dataPath() const;
    QString legacyPath() const;
    void rebuild();
    void log(const QString &line);

    std::vector<TotpAccount> m_accounts;
    QVariantList m_items;
    QStringList m_log;
    QTimer m_timer;
    qint64 m_lastStep;
    QString m_copied;
    bb::system::InvokeManager *m_invoke;
    std::string m_offer; // the whole link, with its secret: never logged, wiped after use
    // The export being read, over all its QR codes so far.
    long long m_importBatch;
    QSet<int> m_importSeen;
    int m_importAdded, m_importAlready, m_importRenamed, m_importUnsupported;
    QString m_state;
    int m_lockMinutes;
    qint64 m_backgroundSince;
    pinvault::DataKey m_key;
    PinJob *m_pinJob;
    QFutureWatcher<void> m_pinWatcher;
    bool startPinJob(PinJob *job);
    QString finishSetPin(PinJob *job);
    QString finishUnlock(PinJob *job);
    QString finishChangePin(PinJob *job);
    void finishBackup(PinJob *job);
    void finishRestore(PinJob *job);
};

#endif
