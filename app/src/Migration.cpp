// SPDX-License-Identifier: MIT
#include "Migration.h"
#include "PinVault.h"

#include <stdint.h>
#include <string.h>

namespace migration {

static const char *const Prefix = "otpauth-migration://offline?";
static const int MaxParts = 100;

static char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }

static bool startsWith(const std::string &s, const char *prefix)
{
    const size_t n = strlen(prefix);
    if (s.size() < n)
        return false;
    for (size_t i = 0; i < n; ++i)
        if (lower(s[i]) != prefix[i])
            return false;
    return true;
}

static int hexVal(char c)
{
    c = lower(c);
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static int b64Val(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    if (c == '+' || c == '-' || c == ' ') // a space is a '+' that some reader has decoded
        return 62;
    return c == '/' || c == '_' ? 63 : -1;
}

// Percent-encoded base64 to bytes.
static bool decodeData(const std::string &in, std::string *out)
{
    unsigned buffer = 0;
    int bits = 0, digits = 0;
    bool padded = false;
    for (size_t i = 0; i < in.size(); ++i) {
        char c = in[i];
        if (c == '%') {
            if (i + 2 >= in.size() || hexVal(in[i + 1]) < 0 || hexVal(in[i + 2]) < 0)
                return false;
            c = char(hexVal(in[i + 1]) * 16 + hexVal(in[i + 2]));
            i += 2;
        }
        if (c == '=') {
            padded = true;
            continue;
        }
        const int v = b64Val(c);
        if (v < 0 || padded)
            return false;
        ++digits;
        buffer = ((buffer << 6) | unsigned(v)) & 0xffffff;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out->push_back(char((buffer >> bits) & 0xff));
        }
    }
    return digits % 4 != 1 && !out->empty();
}

// One protobuf field after the other.
struct Reader {
    const std::string &s;
    size_t pos;
    size_t end;
    bool bad;
    int field, wire;
    uint64_t number;    // wire type 0
    size_t from, size;  // wire type 2

    Reader(const std::string &text, size_t begin, size_t length)
        : s(text), pos(begin), end(begin + length), bad(false), field(0), wire(0), number(0), from(0), size(0) {}

    bool varint(uint64_t *v)
    {
        *v = 0;
        for (int shift = 0; shift < 64 && pos < end; shift += 7) {
            const unsigned char c = (unsigned char)s[pos++];
            *v |= uint64_t(c & 0x7f) << shift;
            if (!(c & 0x80))
                return true;
        }
        return false;
    }

    // False at the end and on an error (then `bad` is set).
    bool next()
    {
        if (bad || pos >= end)
            return false;
        bad = true;
        uint64_t key;
        if (!varint(&key) || (key >> 3) == 0 || (key >> 3) > 0x1fffffff)
            return false;
        field = int(key >> 3);
        wire = int(key & 7);
        if (wire == 0) {
            if (!varint(&number))
                return false;
        } else if (wire == 1 || wire == 5) {
            const size_t n = wire == 1 ? 8 : 4;
            if (end - pos < n)
                return false;
            pos += n;
        } else if (wire == 2) {
            uint64_t n;
            if (!varint(&n) || n > uint64_t(end - pos))
                return false;
            from = pos;
            size = size_t(n);
            pos += size;
        } else {
            return false;
        }
        bad = false;
        return true;
    }
};

// Returns false on damaged data; *usable tells whether AuthBerry can show its codes.
static bool readAccount(const std::string &data, size_t from, size_t size, TotpAccount *a, bool *usable)
{
    uint64_t algorithm = 0, digits = 0, type = 0;
    std::string name;
    Reader r(data, from, size);
    while (r.next()) {
        if (r.wire == 2 && r.field == 1)
            a->secret.assign(data, r.from, r.size);
        else if (r.wire == 2 && r.field == 2)
            name.assign(data, r.from, r.size);
        else if (r.wire == 2 && r.field == 3)
            a->issuer.assign(data, r.from, r.size);
        else if (r.wire == 0 && r.field == 4)
            algorithm = r.number;
        else if (r.wire == 0 && r.field == 5)
            digits = r.number;
        else if (r.wire == 0 && r.field == 6)
            type = r.number;
    }
    if (r.bad)
        return false;
    // The name is often "Issuer:account".
    const size_t colon = name.find(':');
    if (colon != std::string::npos && (a->issuer.empty() || name.substr(0, colon) == a->issuer)) {
        a->issuer = name.substr(0, colon);
        name.erase(0, colon + 1);
        while (!name.empty() && name[0] == ' ')
            name.erase(0, 1);
    }
    a->label = name;
    a->algo = algorithm == 2 ? TotpSha256 : algorithm == 3 ? TotpSha512 : TotpSha1;
    a->digits = digits == 2 ? 8 : 6;
    a->period = 30; // the format has no field for it
    // 0 = not given: SHA-1, 6 digits. Type 1 is counter-based, algorithm 4 is MD5.
    *usable = !a->secret.empty() && algorithm <= 3 && digits <= 2 && type == 2;
    return true;
}

bool isMigration(const std::string &uri)
{
    return startsWith(uri, "otpauth-migration:");
}

static bool readPayload(const std::string &data, Payload *p)
{
    uint64_t count = 0, index = 0;
    Reader r(data, 0, data.size());
    while (r.next()) {
        if (r.wire == 2 && r.field == 1) {
            TotpAccount a;
            bool usable = false;
            const bool ok = readAccount(data, r.from, r.size, &a, &usable);
            if (ok && usable)
                p->accounts.push_back(a);
            else if (ok)
                ++p->unsupported;
            pinvault::wipe(&a.secret);
            if (!ok)
                return false;
        } else if (r.wire == 0 && r.field == 3) {
            count = r.number;
        } else if (r.wire == 0 && r.field == 4) {
            index = r.number;
        } else if (r.wire == 0 && r.field == 5) {
            p->batchId = (long long)(r.number);
        }
    }
    if (count == 0)
        count = 1;
    if (r.bad || count > uint64_t(MaxParts) || index >= count)
        return false;
    p->count = int(count);
    p->index = int(index);
    return true;
}

std::string parse(const std::string &uri, Payload *out)
{
    const char *const damaged = "This Google Authenticator export could not be read. Try scanning it again.";
    if (!startsWith(uri, Prefix))
        return "This is not a Google Authenticator export.";
    const std::string query = uri.substr(strlen(Prefix));
    size_t start = 0;
    while (start < query.size() && query.compare(start, 5, "data=") != 0) {
        const size_t amp = query.find('&', start);
        start = amp == std::string::npos ? query.size() : amp + 1;
    }
    if (start >= query.size())
        return damaged;
    start += 5;
    std::string data;
    Payload p;
    const bool ok = decodeData(query.substr(start, query.find('&', start) - start), &data) && readPayload(data, &p);
    pinvault::wipe(&data);
    if (ok && (!p.accounts.empty() || p.unsupported > 0)) {
        *out = p;
        for (size_t i = 0; i < p.accounts.size(); ++i)
            pinvault::wipe(&p.accounts[i].secret);
        return std::string();
    }
    for (size_t i = 0; i < p.accounts.size(); ++i)
        pinvault::wipe(&p.accounts[i].secret);
    return damaged;
}

} // namespace migration
