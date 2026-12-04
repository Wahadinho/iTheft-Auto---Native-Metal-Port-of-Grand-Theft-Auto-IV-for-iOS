#pragma once

#include <cstddef>
#include <cstdint>

// AES-256-ECB over whole 16-byte blocks, applied 16 times. That is the RPF transform
// (SparkIV). `size` is rounded down to a multiple of 16. Used instead of OpenSSL,
// so there is no libcrypto to build, link or ship (reliberty-builder links on the player's machine).
void AesEcb256(const uint8_t* key, uint8_t* data, size_t size, bool encrypt);
