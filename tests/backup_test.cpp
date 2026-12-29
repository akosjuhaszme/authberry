// SPDX-License-Identifier: MIT
#include "Backup.h"
#include "PinVault.h"

#include <mbedtls/sha256.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static TotpAccount account(const char *issuer, const char *label, const std::string &secret)
{
    TotpAccount a;
    a.issuer = issuer;
    a.label = label;
    a.secret = secret;
    return a;
}

// A file whose encryption is right but whose text is `text`.
static std::string craft(const std::string &text, unsigned iterations = 1000)
{
    pinvault::DataKey key;
    std::string keyFile, blob;
    pinvault::create("password 1", iterations, &key, &keyFile);
    pinvault::seal(key, text, &blob);
    std::string f = "ABK1" + keyFile + blob;
    unsigned char h[32];
    mbedtls_sha256(reinterpret_cast<const unsigned char *>(f.data()), f.size(), h, 0);
    return f + std::string(reinterpret_cast<const char *>(h), 32);
}

int main()
{
    using namespace backup;
    std::vector<TotpAccount> list;
    list.push_back(account("GitHub", "me@example.com", "12345678901234567890"));
    list.push_back(account("", "Caf\xc3\xa9 \xe2\x82\xac", std::string("\0\xff\0binary\0", 10)));
    list.push_back(account("Tab\there", "line\nbreak", "abcdefghijk"));
    list[1].digits = 8;
    list[1].period = 60;
    list[1].algo = TotpSha512;

    // save and restore
    std::string file, file2;
    CHECK(seal(list, "password 1", 1000, &file) == Ok);
    CHECK(seal(list, "password 1", 1000, &file2) == Ok && file != file2);
    CHECK(file.find("GitHub") == std::string::npos && file.find(base32Encode(list[0].secret)) == std::string::npos);
    std::vector<TotpAccount> got;
    CHECK(open(file, "password 1", &got) == Ok);
    CHECK(got.size() == 3 && same(list, got));
    CHECK(got[0].issuer == "GitHub" && got[0].label == "me@example.com" && got[1].label == list[1].label);
    CHECK(got[2].issuer == "Tab here" && got[2].label == "line break");
    for (size_t i = 0; i < got.size(); ++i)
        CHECK(got[i].secret == list[i].secret && totp(got[i], 1234567890) == totp(list[i], 1234567890));
    CHECK(got[1].digits == 8 && got[1].period == 60 && got[1].algo == TotpSha512);

    // wrong password: nothing is touched
    std::vector<TotpAccount> keep(1, list[0]);
    CHECK(open(file, "password 2", &keep) == WrongPassword && keep.size() == 1);
    CHECK(open(file, "", &keep) == WrongPassword);
    CHECK(open(file, "Password 1", &keep) == WrongPassword);

    // any changed byte and any cut is noticed
    for (size_t i = 0; i < file.size(); ++i) {
        std::string bad = file;
        bad[i] = char(bad[i] ^ 1);
        CHECK(open(bad, "password 1", &keep) == (i < 4 ? NotABackup : Damaged));
        CHECK(open(file.substr(0, i), "password 1", &keep) == (i < 4 ? NotABackup : Damaged));
    }
    CHECK(open(file + "x", "password 1", &keep) == Damaged);
    CHECK(open(std::string(MaxFileSize + 1, 'A').replace(0, 4, "ABK1"), "password 1", &keep) == Damaged);
    CHECK(open("a holiday photo", "password 1", &keep) == NotABackup);
    // someone who fixes the checksum still can't change the contents (GCM)
    {
        std::string bad = file.substr(0, file.size() - 32);
        bad[bad.size() - 20] = char(bad[bad.size() - 20] ^ 1);
        unsigned char h[32];
        mbedtls_sha256(reinterpret_cast<const unsigned char *>(bad.data()), bad.size(), h, 0);
        bad.append(reinterpret_cast<const char *>(h), 32);
        CHECK(open(bad, "password 1", &keep) == Damaged);
    }

    // contents that decrypt but make no sense: all or nothing
    const std::string good = "GitHub\tme\tGEZDGNBVGY3TQOJQ\t6\t30\t0\n";
    CHECK(open(craft("AuthBerry backup 1\t1\n" + good), "password 1", &got) == Ok && got.size() == 1);
    CHECK(open(craft("AuthBerry backup 1\t0\n"), "password 1", &got) == Ok && got.empty());
    CHECK(open(craft("AuthBerry backup 2\t1\n" + good), "password 1", &keep) == TooNew);
    CHECK(open(craft("AuthBerry backup 1\t2\n" + good), "password 1", &keep) == Damaged);
    CHECK(open(craft("AuthBerry backup 1\t2\n" + good + "x\ty\t!!\t6\t30\t0\n"), "password 1", &keep) == Damaged);
    CHECK(open(craft("AuthBerry backup 1\t1\nx\ty\tGEZDGNBV\t9\t30\t0\n"), "password 1", &keep) == Damaged);
    CHECK(open(craft("AuthBerry backup 1\t1\nx\ty\tGEZDGNBV\t6\t0\t0\n"), "password 1", &keep) == Damaged);
    CHECK(open(craft("AuthBerry backup 1\t1\nx\ty\tGEZDGNBV\t6\t30\t3\n"), "password 1", &keep) == Damaged);
    CHECK(open(craft("AuthBerry backup 1"), "password 1", &keep) == Damaged);
    CHECK(open(craft(""), "password 1", &keep) == Damaged);
    CHECK(keep.size() == 1 && keep[0].secret == list[0].secret);

    // merge: on an empty phone everything comes back
    std::vector<TotpAccount> phone;
    MergeCount c = merge(list, &phone);
    CHECK(c.added == 3 && c.already == 0 && c.renamed == 0 && same(phone, list));
    // a second time nothing changes
    c = merge(list, &phone);
    CHECK(c.added == 0 && c.already == 3 && phone.size() == 3 && same(phone, list));
    // accounts on the phone win: newer name, newer key, accounts missing from the backup
    phone.clear();
    phone.push_back(account("GitHub renamed", "", list[0].secret));
    phone.push_back(account("", list[1].label.c_str(), "a newer key!"));
    phone.push_back(account("Only here", "", "another key"));
    const std::vector<TotpAccount> before = phone;
    c = merge(list, &phone);
    CHECK(c.added == 2 && c.already == 1 && c.renamed == 1 && phone.size() == 5);
    CHECK(same(before, std::vector<TotpAccount>(phone.begin(), phone.begin() + 3)));
    CHECK(phone[3].label == list[1].label + " (from backup)" && phone[3].secret == list[1].secret);
    // the same key with other settings gives other codes, so it is another account
    std::vector<TotpAccount> other(1, list[0]);
    other[0].digits = 8;
    c = merge(other, &phone);
    CHECK(c.added == 1 && phone.size() == 6);

    if (failures == 0)
        printf("backup: all tests passed\n");
    return failures ? 1 : 0;
}
