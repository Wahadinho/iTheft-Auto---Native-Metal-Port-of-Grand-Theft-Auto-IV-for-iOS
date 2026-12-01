#pragma once

#include <cstddef>
#include <cstdint>

// AES-256-ECB over whole 16-byte blocks, applied 16 times. That is the RPF transform
// (SparkIV). `size` is rounded down to a multiple of 16. The Windows build uses this
// instead of OpenSSL: a mingw libcrypto does not link into the MSVC-ABI executable.
void AesEcb256(const uint8_t* key, uint8_t* data, size_t size, bool encrypt);
