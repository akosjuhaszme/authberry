// SPDX-License-Identifier: MIT
// Google Authenticator export codes. The links were made with Google's own protobuf
// library (test keys only), so the decoder is not checked against itself.
#include "Migration.h"

#include <stdio.h>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

static const std::string First = "otpauth-migration://offline?data=Cj8KFDEyMzQ1Njc4OTAxMjM0NTY3ODkwEhhBQ01FIENvOmpvaG5AZXhhbXBsZS5jb20aB0FDTUUgQ28gASgBMAIKLgoT8PHy8%2FT19vf4%2Bfr7%2FP3%2B%2F%2FvvvhICbWUaDcOBcnbDrXp0xbFyxZEgAigCMAIKJwoUMTIzNDU2Nzg5MDEyMzQ1Njc4OTASB2NvdW50ZXIgASgBMAE4BQohChQxMjM0NTY3ODkwMTIzNDU2Nzg5MBIDbWQ1IAQoATACEAEYASj50rT%2F%2F%2F%2F%2F%2F%2F8B";
static const std::string Part3 = "otpauth-migration://offline?data=Ch0KCmFiY2RlZmdoaWoSCVNob3A6IGJvYiADKAEwAhABGAMgAihN";

int main()
{
    using namespace migration;
    CHECK(isMigration(First) && isMigration("OTPAUTH-MIGRATION://offline?data=x"));
    CHECK(!isMigration("otpauth://totp/x?secret=GEZDGNBV") && !isMigration(""));

    Payload p;
    CHECK(parse(First, &p).empty());
    CHECK(p.accounts.size() == 2 && p.unsupported == 2 && p.count == 1 && p.index == 0 && p.batchId == -1234567);
    const std::string key = "12345678901234567890";
    CHECK(p.accounts[0].secret == key);
    CHECK(p.accounts[0].issuer == "ACME Co" && p.accounts[0].label == "john@example.com");
    CHECK(p.accounts[0].digits == 6 && p.accounts[0].period == 30 && p.accounts[0].algo == TotpSha1);
    CHECK(totp(p.accounts[0], 59) == "287082"); // RFC 6238, the last 6 of 94287082
    CHECK(p.accounts[1].secret.size() == 19 && p.accounts[1].secret[18] == '\xbe');
    CHECK(p.accounts[1].issuer == "\xc3\x81rv\xc3\xadzt\xc5\xb1r\xc5\x91" && p.accounts[1].label == "me");
    CHECK(p.accounts[1].digits == 8 && p.accounts[1].algo == TotpSha256);

    CHECK(parse(Part3, &p).empty());
    CHECK(p.count == 3 && p.index == 2 && p.batchId == 77 && p.accounts.size() == 1);
    CHECK(p.accounts[0].issuer == "Shop" && p.accounts[0].label == "bob" && p.accounts[0].algo == TotpSha512);

    // A reader may have decoded the link already, and turned '+' into a space.
    std::string decoded;
    for (size_t i = 0; i < First.size(); ++i) {
        if (First[i] == '%') {
            const std::string hex = First.substr(i + 1, 2);
            decoded += hex == "2B" ? ' ' : hex == "2F" ? '/' : '=';
            i += 2;
        } else {
            decoded += First[i];
        }
    }
    CHECK(parse(decoded, &p).empty() && p.accounts.size() == 2 && p.accounts[1].secret.size() == 19);

    // Damaged input is refused, and the result of an earlier call stays.
    const char *const bad[] = { "", "otpauth-migration://offline", "otpauth-migration://offline?data=",
                                "otpauth-migration://offline?x=1", "otpauth-migration://offline?data=!!!!",
                                "otpauth-migration://offline?data=%4", "otpauth-migration://offline?data=EAE%3D",
                                "otpauth://totp/x?secret=GEZDGNBV" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        CHECK(!parse(bad[i], &p).empty() && p.accounts.size() == 2);
    // Cut off or changed anywhere: never a crash (run with -fsanitize=address,undefined).
    for (size_t i = 0; i < First.size(); ++i) {
        Payload q;
        parse(First.substr(0, i), &q);
        for (int c = 'A'; c <= 'z'; c += 7) {
            std::string changed = First;
            changed[i] = char(c);
            parse(changed, &q);
        }
    }

    if (failures == 0)
        printf("migration: all tests passed\n");
    return failures ? 1 : 0;
}
