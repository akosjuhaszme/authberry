// SPDX-License-Identifier: MIT
#include "PinVault.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main()
{
    using namespace pinvault;
    const std::string secret("Example\tuser@example.com\tJBSWY3DPEHPK3PXP\t6\t30\t0\n");

    DataKey k;
    std::string keyFile;
    CHECK(create("123456", 1000, &k, &keyFile) == Ok);
    CHECK(k.valid && keyFile.size() == KeyFileSize && iterationsOf(keyFile) == 1000);

    std::string blob, blob2, plain;
    CHECK(seal(k, secret, &blob) == Ok);
    CHECK(blob.size() == secret.size() + DataOverhead);
    CHECK(blob.find("JBSWY3DP") == std::string::npos);
    CHECK(seal(k, secret, &blob2) == Ok && blob != blob2); // fresh nonce
    CHECK(open(k, blob, &plain) == Ok && plain == secret);

    // unlock with the PIN gives the same data key
    DataKey k2;
    CHECK(unlock(keyFile, "123456", &k2) == Ok && memcmp(k.bytes, k2.bytes, KeySize) == 0);
    CHECK(open(k2, blob, &plain) == Ok && plain == secret);
    DataKey k3;
    CHECK(unlock(keyFile, "123457", &k3) == WrongPin && !k3.valid);
    CHECK(unlock(keyFile, "", &k3) == WrongPin);

    // change PIN: new key file, old data still opens, old PIN no longer works
    std::string keyFile2;
    CHECK(rewrap(k2, "correct horse", 2000, &keyFile2) == Ok && keyFile2 != keyFile);
    DataKey k4;
    CHECK(unlock(keyFile2, "123456", &k4) == WrongPin);
    CHECK(unlock(keyFile2, "correct horse", &k4) == Ok);
    CHECK(open(k4, blob, &plain) == Ok && plain == secret);

    // tampering
    std::string keep("keep"), bad = blob;
    bad[20] ^= 1;
    CHECK(open(k, bad, &keep) == Corrupt && keep == "keep");
    bad = blob;
    bad[5] ^= 1; // nonce (AAD)
    CHECK(open(k, bad, &keep) == Corrupt);
    CHECK(open(k, "PVD1", &keep) == Corrupt);
    bad = keyFile;
    bad[10] ^= 1; // salt
    CHECK(unlock(bad, "123456", &k3) == WrongPin);
    bad = keyFile;
    bad[4] = bad[5] = bad[6] = bad[7] = 0;
    CHECK(unlock(bad, "123456", &k3) == Corrupt);
    CHECK(unlock(keyFile.substr(1), "123456", &k3) == Corrupt);

    // binary data, 1 MB, and empty
    std::string big(1 << 20, '\0');
    for (size_t i = 0; i < big.size(); ++i)
        big[i] = char(i * 131 + (i >> 9));
    std::string bigBlob, bigOut;
    CHECK(seal(k, big, &bigBlob) == Ok && open(k, bigBlob, &bigOut) == Ok && bigOut == big);
    std::string e, eo("x");
    CHECK(seal(k, "", &e) == Ok && open(k, e, &eo) == Ok && eo.empty());

    unsigned it = calibrateIterations(50, 20000, 5000000);
    CHECK(it >= 20000 && it <= 5000000);
    printf("calibrated %u iterations for 50 ms on this machine\n", it);

    std::string w("secret");
    wipe(&w);
    CHECK(w.empty());
    k.wipe();
    std::string x;
    CHECK(!k.valid && seal(k, "a", &x) == Failed);

    if (failures == 0)
        printf("pinvault: all tests passed\n");
    return failures ? 1 : 0;
}
