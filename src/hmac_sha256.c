#include "hmac_sha256.h"
#include "sha256.h"
#include <string.h>

#define SHA256_BLOCK 64

void hmac_sha256(const uint8_t *key, size_t key_len,
                  const uint8_t *data, size_t data_len,
                  uint8_t out[32]) {
    uint8_t key_block[SHA256_BLOCK];
    memset(key_block, 0, sizeof(key_block));

    if (key_len > SHA256_BLOCK) {
        sha256(key, key_len, key_block); /* digest (32 bytes) fits, rest stays 0 */
    } else {
        memcpy(key_block, key, key_len);
    }

    uint8_t ipad[SHA256_BLOCK], opad[SHA256_BLOCK];
    for (int i = 0; i < SHA256_BLOCK; i++) {
        ipad[i] = key_block[i] ^ 0x36;
        opad[i] = key_block[i] ^ 0x5c;
    }

    sha256_ctx ctx;
    uint8_t inner[32];
    sha256_init(&ctx);
    sha256_update(&ctx, ipad, SHA256_BLOCK);
    sha256_update(&ctx, data, data_len);
    sha256_final(&ctx, inner);

    sha256_init(&ctx);
    sha256_update(&ctx, opad, SHA256_BLOCK);
    sha256_update(&ctx, inner, 32);
    sha256_final(&ctx, out);
}
