#!/bin/bash
# Static OpenSSL for the Windows x64 presets. Built with mingw (x64 Microsoft C ABI) because
# vcpkg's Windows openssl port drives nmake. AES-256-ECB is all the game needs from libcrypto.
set -euo pipefail

PREFIX=/opt/openssl-win
if [ -f "$PREFIX/lib/libcrypto.a" ]; then
    exit 0
fi

VER=3.4.1
SHA=002a2d6b30b58bf4bea46c43bdd96365aaf8daa6c428782aa4feee06da197df3
WORKDIR=$(mktemp -d)
trap 'rm -rf "$WORKDIR"' EXIT
cd "$WORKDIR"
curl -fL --retry 3 -o openssl.tar.gz \
    "https://github.com/openssl/openssl/releases/download/openssl-${VER}/openssl-${VER}.tar.gz"
echo "${SHA}  openssl.tar.gz" | sha256sum -c -
tar -xzf openssl.tar.gz
cd "openssl-${VER}"
./Configure mingw64 no-shared no-tests no-docs no-asm \
    --cross-compile-prefix=x86_64-w64-mingw32- \
    --prefix="$PREFIX" --libdir=lib
make -j"$(nproc)"
make install_sw
