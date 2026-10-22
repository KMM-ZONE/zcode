#include "pbkdf2.h"
#include "hmac_sha256.h"
#include <string.h>
#include <stdlib.h>

static void xor_block(uint8_t *dst, const uint8_t *src, size_t len) {
    for (size_t i = 0; i < len; i++) dst[i] ^= src[i];
}

void pbkdf2_hmac_sha256(const uint8_t *password, size_t password_len,
                         const uint8_t *salt, size_t salt_len,
                         uint32_t iterations,
                         uint8_t *out, size_t out_len) {
    uint32_t block_index = 1;
    size_t produced = 0;

    uint8_t *salt_plus_index = (uint8_t *)malloc(salt_len + 4);
    memcpy(salt_plus_index, salt, salt_len);

    while (produced < out_len) {
        salt_plus_index[salt_len]   = (uint8_t)(block_index >> 24);
        salt_plus_index[salt_len+1] = (uint8_t)(block_index >> 16);
        salt_plus_index[salt_len+2] = (uint8_t)(block_index >> 8);
        salt_plus_index[salt_len+3] = (uint8_t)(block_index);

        uint8_t u[32], t[32];
        hmac_sha256(password, password_len, salt_plus_index, salt_len + 4, u);
        memcpy(t, u, 32);

        for (uint32_t i = 1; i < iterations; i++) {
            uint8_t next[32];
            hmac_sha256(password, password_len, u, 32, next);
            memcpy(u, next, 32);
            xor_block(t, u, 32);
        }

        size_t take = (out_len - produced) < 32 ? (out_len - produced) : 32;
        memcpy(out + produced, t, take);
        produced += take;
        block_index++;
    }

    free(salt_plus_index);
}
