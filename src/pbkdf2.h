#ifndef ZCODE_PBKDF2_H
#define ZCODE_PBKDF2_H

#include <stdint.h>
#include <stddef.h>

/* RFC 2898, HMAC-SHA256 as the PRF. out_len may be any length (loops over
 * as many 32-byte blocks as needed), though zcode only ever asks for 32. */
void pbkdf2_hmac_sha256(const uint8_t *password, size_t password_len,
                         const uint8_t *salt, size_t salt_len,
                         uint32_t iterations,
                         uint8_t *out, size_t out_len);

#endif
