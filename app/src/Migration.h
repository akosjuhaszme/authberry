// SPDX-License-Identifier: MIT
// Accounts exported by Google Authenticator ("Transfer accounts > Export accounts"):
// otpauth-migration://offline?data=<base64 of a protobuf message>. Written from the
// publicly known message layout. Plain C++, so the host tests cover it.
#ifndef MIGRATION_H
#define MIGRATION_H

#include "Totp.h"

#include <string>
#include <vector>

namespace migration {

struct Payload {
    std::vector<TotpAccount> accounts;
    int unsupported;  // counter-based (HOTP), MD5 or keyless entries that were left out
    // A long export is split over several QR codes: this is part `index` (from 0) of `count`.
    int index;
    int count;
    long long batchId; // the same in every part of one export
    Payload() : unsupported(0), index(0), count(1), batchId(0) {}
};

bool isMigration(const std::string &uri);

// Returns "" or a short English error text. *out is only touched on success.
std::string parse(const std::string &uri, Payload *out);

} // namespace migration

#endif
