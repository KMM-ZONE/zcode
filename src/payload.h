#ifndef ZCODE_PAYLOAD_H
#define ZCODE_PAYLOAD_H

#include <stdint.h>
#include <stddef.h>
// See zcode.c: bare include, not a relative path.
#include "zcode.h"

/* Field sizes, chosen to fit comfortably inside ZCODE_BIT_CAPACITY (see
 * README.md "Capacity budget" for the full arithmetic). Truncating the
 * PBKDF2 and HMAC outputs below their natural 32 bytes is a deliberate,
 * documented tradeoff, not an oversight — see the comments at each site.
 */
#define PL_MAX_USER_ID   32   /* bytes; caller's user_id is truncated to this */
#define PL_SALT_LEN      8
#define PL_PINHASH_LEN   16   /* truncated PBKDF2 output — still vastly larger
                                  than a 4-6 digit PIN's real entropy (<=20
                                  bits); this is about codeword budget, not
                                  weakening the PIN check. */
#define PL_AUTHTAG_LEN   16   /* truncated HMAC-SHA256 output */
#define PL_CHECKSUM_LEN  4

/* Maximum possible encoded size: 1 (version) + 1 (flags) + 1 (userid len)
 * + PL_MAX_USER_ID + 4 (expiry) + PL_SALT_LEN + PL_PINHASH_LEN
 * + PL_CHECKSUM_LEN + PL_AUTHTAG_LEN */
#define PL_MAX_ENCODED_LEN (1 + 1 + 1 + PL_MAX_USER_ID + 4 + PL_SALT_LEN + PL_PINHASH_LEN + PL_CHECKSUM_LEN + PL_AUTHTAG_LEN)

typedef struct {
    zcode_type type;
    char     user_id[PL_MAX_USER_ID + 1]; /* +1 for NUL during building; not stored on wire */
    uint8_t  user_id_len;
    uint32_t expiry;
    int      has_pin;
    uint8_t  salt[PL_SALT_LEN];
    uint8_t  pin_hash[PL_PINHASH_LEN];
} pl_fields;

/* Encodes fields + CRC32 checksum + HMAC auth tag into out (caller-sized
 * buffer, PL_MAX_ENCODED_LEN is always sufficient). Returns encoded length,
 * or 0 on invalid input (e.g. user_id too long). */
size_t payload_encode(const pl_fields *fields,
                       const uint8_t *app_secret, size_t app_secret_len,
                       uint8_t *out);

/* Verifies checksum + HMAC, then decodes. Returns ZCODE_OK, ZCODE_ERR_CHECKSUM,
 * or ZCODE_ERR_TAMPERED. Does NOT check expiry/PIN — that's the caller's job
 * (zcode_decode_payload_bits), since this function has no concept of "now". */
zcode_status payload_decode(const uint8_t *data, size_t len,
                             const uint8_t *app_secret, size_t app_secret_len,
                             pl_fields *out);

#endif
