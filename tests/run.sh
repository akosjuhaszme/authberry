#!/bin/bash
# Host tests: code generator (RFC 4226/6238 vectors), import, PinVault, backup file. Needs Mbed TLS:
# .github/scripts/fetch-mbedtls.sh fetches it.
set -euo pipefail
cd "$(dirname "$0")/.."
bash .github/scripts/fetch-mbedtls.sh >/dev/null
M=app/3rdparty/mbedtls
mkdir -p build/tests
for c in $M/library/*.c; do
    o=build/tests/$(basename "$c" .c).o
    [ -f "$o" ] || echo "$c $o"
done | xargs -r -P "$(nproc)" -L 1 sh -c 'cc -std=c99 -O1 -I'"$M"'/include -I'"$M"'/library -c "$0" -o "$1"'
build() { # build <test> <sources>
    local name=$1
    shift
    c++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -Iapp/src -I$M/include "tests/$name.cpp" "$@" build/tests/*.o -o "build/tests/$name"
}
build totp_test app/src/Totp.cpp
build migration_test app/src/Migration.cpp app/src/PinVault.cpp app/src/Totp.cpp
build pinvault_test app/src/PinVault.cpp
build backup_test app/src/Backup.cpp app/src/PinVault.cpp app/src/Totp.cpp
build/tests/totp_test
build/tests/migration_test
build/tests/pinvault_test
build/tests/backup_test
