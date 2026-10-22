#include "payload.h"
#include "crc32.h"
#include "hmac_sha256.h"
#include <string.h>

/* flags bits */
#define FLAG_TYPE_TEMPORARY 0x01
#define FLAG_HAS_PIN        0x02

size_t payload_encode(const pl_fields *f,
                       const uint8_t *app_secret, size_t app_secret_len,
                       uint8_t *out) {
    if (f->user_id_len > PL_MAX_USER_ID) return 0;

    size_t p = 0;
    out[p++] = 1; /* version */

    uint8_t flags = 0;
    if (f->type == ZCODE_TYPE_TEMPORARY) flags |= FLAG_TYPE_TEMPORARY;
    if (f->has_pin) flags |= FLAG_HAS_PIN;
    out[p++] = flags;

    out[p++] = f->user_id_len;
    memcpy(out + p, f->user_id, f->user_id_len);
    p += f->user_id_len;

    if (f->type == ZCODE_TYPE_TEMPORARY) {
        out[p++] = (uint8_t)(f->expiry >> 24);
        out[p++] = (uint8_t)(f->expiry >> 16);
        out[p++] = (uint8_t)(f->expiry >> 8);
        out[p++] = (uint8_t)(f->expiry);

        if (f->has_pin) {
            memcpy(out + p, f->salt, PL_SALT_LEN); p += PL_SALT_LEN;
            memcpy(out + p, f->pin_hash, PL_PINHASH_LEN); p += PL_PINHASH_LEN;
        }
    }

    /* checksum over everything written so far */
    uint32_t crc = crc32_compute(out, p);
    out[p++] = (uint8_t)(crc >> 24);
    out[p++] = (uint8_t)(crc >> 16);
    out[p++] = (uint8_t)(crc >> 8);
    out[p++] = (uint8_t)(crc);

    /* auth tag over everything written so far (fields + checksum) */
    uint8_t full_tag[32];
    hmac_sha256(app_secret, app_secret_len, out, p, full_tag);
    memcpy(out + p, full_tag, PL_AUTHTAG_LEN);
    p += PL_AUTHTAG_LEN;

    return p;
}

zcode_status payload_decode(const uint8_t *data, size_t len,
                             const uint8_t *app_secret, size_t app_secret_len,
                             pl_fields *out) {
    /* Parse FORWARD from the start to find exactly where the
     * self-describing fields end, rather than assuming `len` is the
     * real encoded length. This matters because the caller (zcode.c)
     * passes a fixed-size, zero-padded buffer (RS_DATA_LEN bytes) — the
     * real encoded payload is usually shorter, and treating `len` as
     * exact would read the checksum/auth-tag out of the zero padding
     * instead of the real data. */
    if (len < 3) return ZCODE_ERR_NOT_DECODABLE;

    size_t p = 0;
    if (data[p] != 1) return ZCODE_ERR_NOT_DECODABLE; /* unknown version */
    p++;

    uint8_t flags = data[p++];
    zcode_type type = (flags & FLAG_TYPE_TEMPORARY) ? ZCODE_TYPE_TEMPORARY : ZCODE_TYPE_PERMANENT;
    int has_pin = (flags & FLAG_HAS_PIN) ? 1 : 0;

    uint8_t uid_len = data[p++];
    if (uid_len > PL_MAX_USER_ID || p + uid_len > len) return ZCODE_ERR_NOT_DECODABLE;
    size_t uid_offset = p;
    p += uid_len;

    size_t expiry_offset = 0, salt_offset = 0, pinhash_offset = 0;
    uint32_t expiry = 0;

    if (type == ZCODE_TYPE_TEMPORARY) {
        if (p + 4 > len) return ZCODE_ERR_NOT_DECODABLE;
        expiry_offset = p;
        expiry = ((uint32_t)data[p] << 24) | ((uint32_t)data[p+1] << 16) |
                 ((uint32_t)data[p+2] << 8) | (uint32_t)data[p+3];
        p += 4;

        if (has_pin) {
            if (p + PL_SALT_LEN + PL_PINHASH_LEN > len) return ZCODE_ERR_NOT_DECODABLE;
            salt_offset = p; p += PL_SALT_LEN;
            pinhash_offset = p; p += PL_PINHASH_LEN;
        }
    }

    /* p now points exactly one past the real fields — checksum and the
     * auth tag follow immediately here, regardless of how much zero
     * padding sits after them in a fixed-size buffer. */
    size_t body_len = p;
    if (body_len + PL_CHECKSUM_LEN + PL_AUTHTAG_LEN > len) return ZCODE_ERR_NOT_DECODABLE;

    uint32_t stored_crc = ((uint32_t)data[body_len] << 24) | ((uint32_t)data[body_len+1] << 16) |
                           ((uint32_t)data[body_len+2] << 8) | (uint32_t)data[body_len+3];
    uint32_t actual_crc = crc32_compute(data, body_len);
    if (actual_crc != stored_crc) return ZCODE_ERR_CHECKSUM;

    size_t body_and_checksum_len = body_len + PL_CHECKSUM_LEN;
    const uint8_t *tag = data + body_and_checksum_len;
    uint8_t expected_tag[32];
    hmac_sha256(app_secret, app_secret_len, data, body_and_checksum_len, expected_tag);
    if (memcmp(expected_tag, tag, PL_AUTHTAG_LEN) != 0) return ZCODE_ERR_TAMPERED;

    /* Checksum and auth tag both verified — now safe to commit to `out`. */
    out->type = type;
    out->has_pin = has_pin;
    memcpy(out->user_id, data + uid_offset, uid_len);
    out->user_id[uid_len] = '\0';
    out->user_id_len = uid_len;
    out->expiry = expiry;
    if (salt_offset) memcpy(out->salt, data + salt_offset, PL_SALT_LEN);
    if (pinhash_offset) memcpy(out->pin_hash, data + pinhash_offset, PL_PINHASH_LEN);
    (void)expiry_offset;

    return ZCODE_OK;
}
