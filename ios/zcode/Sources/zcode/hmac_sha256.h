#ifndef ZCODE_HMAC_SHA256_H
#define ZCODE_HMAC_SHA256_H

#include <stdint.h>
#include <stddef.h>

/* RFC 2104. out must be 32 bytes. */
void hmac_sha256(const uint8_t *key, size_t key_len,
                  const uint8_t *data, size_t data_len,
                  uint8_t out[32]);

#endif
