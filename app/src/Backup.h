// SPDX-License-Identifier: MIT
// The encrypted backup file. Plain C++ (no Qt), so the host tests cover it.
//
//   "ABK1" | PinVault key file (92 bytes) | PinVault data blob | SHA-256 of everything before it
//
// The key file wraps a random key made only for this backup with the backup password; the app's
// own PIN and data key are not in it. The plain SHA-256 is no protection against an attacker (the
// AES-GCM tags are), it only tells a damaged file from a wrong password.
#ifndef BACKUP_H
#define BACKUP_H

#include "Totp.h"

#include <string>
#include <vector>

namespace backup {

enum Result { Ok = 0, WrongPassword, NotABackup, Damaged, TooNew, Failed };

const size_t MaxFileSize = 1024 * 1024;
const size_t MinPasswordLength = 10;

Result seal(const std::vector<TotpAccount> &accounts, const std::string &password, unsigned iterations,
            std::string *file);
// All or nothing: *accounts is only touched when every account in the file was read.
Result open(const std::string &file, const std::string &password, std::vector<TotpAccount> *accounts);

// True if both lists hold the same accounts in the same order.
bool same(const std::vector<TotpAccount> &a, const std::vector<TotpAccount> &b);

struct MergeCount {
    int added;
    int already;  // the same key was there: the account on the phone stays as it is
    int renamed;  // of the added: another key had the same name, so " <mark>" was appended
};
// Adds what is missing. Never changes or removes an account that is already in *accounts.
MergeCount merge(const std::vector<TotpAccount> &incoming, std::vector<TotpAccount> *accounts,
                 const std::string &mark = "(from backup)");

void wipe(std::vector<TotpAccount> *accounts);

} // namespace backup

#endif
