#!/bin/bash
# Host tests for the code generator (RFC 4226/6238 vectors). Needs Mbed TLS:
# .github/scripts/fetch-mbedtls.sh fetches it.
set -euo pipefail
cd "$(dirname "$0")/.."
bash .github/scripts/fetch-mbedtls.sh >/dev/null
M=app/3rdparty/mbedtls
mkdir -p build/tests
objs=""
for c in $M/library/*.c; do
    o=build/tests/$(basename "$c" .c).o
    [ -f "$o" ] || cc -std=c99 -O1 -I$M/include -I$M/library -c "$c" -o "$o"
    objs="$objs $o"
done
c++ -std=c++11 -Wall -Iapp/src -I$M/include tests/totp_test.cpp app/src/Totp.cpp $objs -o build/tests/totp_test
c++ -std=c++11 -Wall -Iapp/src -I$M/include tests/pinvault_test.cpp app/src/PinVault.cpp $objs -o build/tests/pinvault_test
build/tests/pinvault_test
build/tests/totp_test
c++ -std=c++11 -Wall -Iapp/src -I$M/include tests/pinvault_test.cpp app/src/PinVault.cpp $objs -o build/tests/pinvault_test
build/tests/pinvault_test
