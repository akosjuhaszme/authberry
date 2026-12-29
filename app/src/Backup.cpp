// SPDX-License-Identifier: MIT
#include "Backup.h"
#include "PinVault.h"

#include <mbedtls/sha256.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace backup {

static const char Magic[] = "ABK1";
static const size_t MagicSize = 4;
static const size_t HashSize = 32;
static const char Title[] = "AuthBerry backup ";
// A made-up file must not keep the phone busy for hours.
static const unsigned MaxIterations = 10000000;

static std::string number(int n)
{
    char buf[16];
    snprintf(buf, sizeof buf, "%d", n);
    return buf;
}

// Digits only, 1 to 6 of them; -1 otherwise.
static int parseNumber(const std::string &s)
{
    if (s.empty() || s.size() > 6 || s.find_first_not_of("0123456789") != std::string::npos)
        return -1;
    return atoi(s.c_str());
}

static std::string field(const std::string &s)
{
    std::string out(s);
    for (size_t i = 0; i < out.size(); ++i)
        if (out[i] == '\t' || out[i] == '\n')
            out[i] = ' ';
    return out;
}

static std::vector<std::string> split(const std::string &s, char separator)
{
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t end = s.find(separator, start);
        out.push_back(s.substr(start, end == std::string::npos ? end : end - start));
        if (end == std::string::npos)
            return out;
        start = end + 1;
    }
}

static void wipeAll(std::vector<std::string> *v)
{
    for (size_t i = 0; i < v->size(); ++i)
        pinvault::wipe(&(*v)[i]);
}

// "AuthBerry backup 1 \t count", then one account per line:
// issuer \t label \t base32 key \t digits \t period \t algorithm
static std::string encode(const std::vector<TotpAccount> &accounts)
{
    std::string out = std::string(Title) + "1\t" + number(int(accounts.size())) + "\n";
    // Room for everything at once, so no copies of the keys are left behind while it grows.
    size_t room = out.size();
    for (size_t i = 0; i < accounts.size(); ++i)
        room += accounts[i].issuer.size() + accounts[i].label.size() + accounts[i].secret.size() * 2 + 48;
    out.reserve(room);
    for (size_t i = 0; i < accounts.size(); ++i) {
        const TotpAccount &a = accounts[i];
        std::string key = base32Encode(a.secret);
        out += field(a.issuer);
        out += '\t';
        out += field(a.label);
        out += '\t';
        out += key;
        out += '\t';
        out += number(a.digits);
        out += '\t';
        out += number(a.period);
        out += '\t';
        out += number(int(a.algo));
        out += '\n';
        pinvault::wipe(&key);
    }
    return out;
}

static bool decodeLine(const std::string &line, TotpAccount *a)
{
    std::vector<std::string> p = split(line, '\t');
    bool ok = p.size() == 6 && base32Decode(p[2], &a->secret);
    if (ok) {
        a->issuer = p[0];
        a->label = p[1];
        a->digits = parseNumber(p[3]);
        a->period = parseNumber(p[4]);
        const int algo = parseNumber(p[5]);
        ok = a->digits >= 6 && a->digits <= 8 && a->period >= 1 && algo >= 0 && algo <= 2;
        if (ok)
            a->algo = TotpAlgo(algo);
    }
    wipeAll(&p);
    return ok;
}

static Result decode(const std::string &text, std::vector<TotpAccount> *accounts)
{
    const size_t titleSize = sizeof Title - 1;
    if (text.compare(0, titleSize, Title) != 0)
        return Damaged;
    std::vector<std::string> lines = split(text, '\n');
    const std::vector<std::string> head = split(lines[0].substr(titleSize), '\t');
    Result r = Ok;
    if (head[0] != "1")
        r = TooNew;
    // The last line ends with a newline too, so one empty piece follows it.
    else if (head.size() != 2 || !lines.back().empty() || parseNumber(head[1]) != int(lines.size()) - 2)
        r = Damaged;
    std::vector<TotpAccount> read;
    if (r == Ok) {
        read.reserve(lines.size());
        for (size_t i = 1; r == Ok && i + 1 < lines.size(); ++i) {
            TotpAccount a;
            if (decodeLine(lines[i], &a))
                read.push_back(a);
            else
                r = Damaged;
            pinvault::wipe(&a.secret);
        }
    }
    wipeAll(&lines);
    if (r == Ok)
        accounts->swap(read);
    wipe(&read);
    return r;
}

static bool hash(const std::string &data, size_t len, std::string *out)
{
    unsigned char h[HashSize];
    if (mbedtls_sha256(reinterpret_cast<const unsigned char *>(data.data()), len, h, 0) != 0)
        return false;
    out->assign(reinterpret_cast<const char *>(h), HashSize);
    return true;
}

Result seal(const std::vector<TotpAccount> &accounts, const std::string &password, unsigned iterations,
            std::string *file)
{
    if (!file || iterations > MaxIterations)
        return Failed;
    pinvault::DataKey key;
    std::string keyFile, blob, sum;
    if (pinvault::create(password, iterations, &key, &keyFile) != pinvault::Ok)
        return Failed;
    std::string text = encode(accounts);
    const bool ok = pinvault::seal(key, text, &blob) == pinvault::Ok;
    pinvault::wipe(&text);
    if (!ok)
        return Failed;
    std::string out = std::string(Magic) + keyFile + blob;
    if (!hash(out, out.size(), &sum))
        return Failed;
    out += sum;
    if (out.size() > MaxFileSize)
        return Failed;
    file->swap(out);
    return Ok;
}

Result open(const std::string &file, const std::string &password, std::vector<TotpAccount> *accounts)
{
    if (!accounts)
        return Failed;
    if (file.compare(0, MagicSize, Magic) != 0)
        return NotABackup;
    const size_t minimum = MagicSize + pinvault::KeyFileSize + pinvault::DataOverhead + HashSize;
    if (file.size() < minimum || file.size() > MaxFileSize)
        return Damaged;
    std::string sum;
    const size_t body = file.size() - HashSize;
    if (!hash(file, body, &sum))
        return Failed;
    if (file.compare(body, HashSize, sum) != 0)
        return Damaged;
    const std::string keyFile = file.substr(MagicSize, pinvault::KeyFileSize);
    const unsigned iterations = pinvault::iterationsOf(keyFile);
    if (iterations == 0 || iterations > MaxIterations)
        return Damaged;
    pinvault::DataKey key;
    const pinvault::Result k = pinvault::unlock(keyFile, password, &key);
    if (k != pinvault::Ok)
        return k == pinvault::WrongPin ? WrongPassword : k == pinvault::Corrupt ? Damaged : Failed;
    const size_t start = MagicSize + pinvault::KeyFileSize;
    std::string text;
    const pinvault::Result d = pinvault::open(key, file.substr(start, body - start), &text);
    if (d != pinvault::Ok)
        return d == pinvault::Corrupt ? Damaged : Failed;
    const Result r = decode(text, accounts);
    pinvault::wipe(&text);
    return r;
}

bool same(const std::vector<TotpAccount> &a, const std::vector<TotpAccount> &b)
{
    std::string x = encode(a), y = encode(b);
    const bool equal = x == y;
    pinvault::wipe(&x);
    pinvault::wipe(&y);
    return equal;
}

static bool sameCodes(const TotpAccount &a, const TotpAccount &b)
{
    return a.secret == b.secret && a.digits == b.digits && a.period == b.period && a.algo == b.algo;
}

MergeCount merge(const std::vector<TotpAccount> &incoming, std::vector<TotpAccount> *accounts,
                 const std::string &mark)
{
    MergeCount count = { 0, 0, 0 };
    for (size_t i = 0; i < incoming.size(); ++i) {
        TotpAccount a = incoming[i];
        bool have = false, nameTaken = false;
        for (size_t j = 0; j < accounts->size() && !have; ++j) {
            const TotpAccount &b = (*accounts)[j];
            have = sameCodes(a, b);
            nameTaken = nameTaken || (a.issuer == b.issuer && a.label == b.label);
        }
        if (have) {
            ++count.already;
        } else {
            if (nameTaken) {
                a.label += (a.label.empty() ? "" : " ") + mark;
                ++count.renamed;
            }
            accounts->push_back(a);
            ++count.added;
        }
        pinvault::wipe(&a.secret);
    }
    return count;
}

void wipe(std::vector<TotpAccount> *accounts)
{
    for (size_t i = 0; i < accounts->size(); ++i)
        pinvault::wipe(&(*accounts)[i].secret);
    accounts->clear();
}

} // namespace backup
