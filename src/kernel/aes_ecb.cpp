#include "aes_ecb.h"

#define AES256 1
#define CBC 0
#define CTR 0
#include "aes.c"

void AesEcb256(const uint8_t* key, uint8_t* data, size_t size, bool encrypt)
{
    AES_ctx ctx{};
    AES_init_ctx(&ctx, key);
    const size_t length = size & ~size_t(15);
    for (int pass = 0; pass < 16; ++pass)
    {
        for (size_t offset = 0; offset < length; offset += 16)
        {
            if (encrypt)
                AES_ECB_encrypt(&ctx, data + offset);
            else
                AES_ECB_decrypt(&ctx, data + offset);
        }
    }
}
