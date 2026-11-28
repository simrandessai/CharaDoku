#!/bin/sh
# Build and run the CharaDoku C backend on Linux or macOS.
set -e

cd "$(dirname "$0")"

if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists openssl; then
    OPENSSL_FLAGS=$(pkg-config --cflags --libs openssl)
else
    OPENSSL_FLAGS="-lcrypto"
fi

gcc -Wall -Wextra -O2 c_backend/server.c -o charadoku_server -pthread $OPENSSL_FLAGS
./charadoku_server
