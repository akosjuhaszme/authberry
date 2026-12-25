// SPDX-License-Identifier: MIT
// RFC 6238 Appendix B test vectors + otpauth parsing.
#include "Totp.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(bool ok, const char *what)
{
    if (!ok) {
        printf("FAIL: %s\n", what);
        ++failures;
    }
}

int main()
{
    const std::string k1 = "12345678901234567890";
    const std::string k256 = "12345678901234567890123456789012";
    const std::string k512 = "1234567890123456789012345678901234567890123456789012345678901234";
    struct { long long t; const char *s1, *s256, *s512; } v[] = {
        { 59LL, "94287082", "46119246", "90693936" },
        { 1111111109LL, "07081804", "68084774", "25091201" },
        { 1111111111LL, "14050471", "67062674", "99943326" },
        { 1234567890LL, "89005924", "91819424", "93441116" },
        { 2000000000LL, "69279037", "90698825", "38618901" },
        { 20000000000LL, "65353130", "77737706", "47863826" },
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        TotpAccount a;
        a.digits = 8;
        a.secret = k1;
        check(totp(a, v[i].t) == v[i].s1, "sha1");
        a.algo = TotpSha256;
        a.secret = k256;
        check(totp(a, v[i].t) == v[i].s256, "sha256");
        a.algo = TotpSha512;
        a.secret = k512;
        check(totp(a, v[i].t) == v[i].s512, "sha512");
    }
    // RFC 4226 Appendix D (HOTP, 6 digits).
    const char *h[] = { "755224", "287082", "359152", "969429", "338314", "254676", "287922", "162583", "399871", "520489" };
    for (int i = 0; i < 10; ++i)
        check(hotp(k1, uint64_t(i), 6, TotpSha1) == h[i], "hotp");

    std::string raw;
    check(base32Decode("GEZD GNBV-GY3T QOJQ gezdgnbvgy3tqojq", &raw) && raw == k1, "base32 decode");
    check(base32Encode(k1) == "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", "base32 encode");
    check(!base32Decode("not*valid", &raw), "base32 invalid");

    TotpAccount a;
    check(parseOtpauth("otpauth://totp/ACME%20Co:john.doe@email.com?secret=HXDMVJECJJWSRB3HWIZR4IFUGFTMXBOZ&issuer=ACME%20Co&algorithm=SHA1&digits=6&period=30", &a).empty(), "uri ok");
    check(a.issuer == "ACME Co" && a.label == "john.doe@email.com" && a.digits == 6 && a.period == 30 && a.secret.size() == 20, "uri fields");
    check(!parseOtpauth("otpauth://hotp/x?secret=GEZDGNBV&counter=1", &a).empty(), "hotp refused");
    check(!parseOtpauth("https://example.com", &a).empty(), "not otpauth");
    check(findOtpauth("Key: OTPAUTH://totp/x?secret=GEZDGNBV\nbye") == "OTPAUTH://totp/x?secret=GEZDGNBV", "link in a text");
    check(findOtpauth("otpauth://totp/x?secret=GEZDGNBV") == "otpauth://totp/x?secret=GEZDGNBV", "link alone");
    check(findOtpauth("https://example.com otpauth:/").empty(), "no link in the text");
    check(!parseOtpauth("otpauth://totp/x?issuer=y", &a).empty(), "no secret");
    check(parseOtpauth("otpauth://totp/GitHub:me?secret=GEZDGNBVGY3TQOJQ&algorithm=SHA256&digits=8", &a).empty() && a.algo == TotpSha256 && a.digits == 8, "sha256 uri");

    printf(failures ? "%d failures\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
