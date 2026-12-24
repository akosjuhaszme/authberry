// SPDX-License-Identifier: MIT
#ifndef ACCOUNTS_H
#define ACCOUNTS_H

#include "Totp.h"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <vector>

// The list of accounts and their current codes. Secrets stay in the app's own
// data folder on the phone; they never go to the log, the clipboard or the network.
class Accounts : public QObject
{
    Q_OBJECT
    // [{ title, subtitle, code, period, left }] for the list
    Q_PROPERTY(QVariantList items READ items NOTIFY codesChanged)
    // Seconds until the 30-second codes change.
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY tick)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
public:
    explicit Accounts(QObject *parent = 0);

    QVariantList items() const { return m_items; }
    int secondsLeft() const;
    QString logText() const { return m_log.join("\n"); }

    // Returns "" or an error text to show.
    Q_INVOKABLE QString addUri(const QString &uri);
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

private slots:
    void onTick();
    void clearClipboard();

private:
    void load();
    void save();
    void rebuild();
    void log(const QString &line);
    QString storePath() const;

    std::vector<TotpAccount> m_accounts;
    QVariantList m_items;
    QStringList m_log;
    QTimer m_timer;
    qint64 m_lastStep;
    QString m_copied;
};

#endif
