// Bare include, resolved via the -Iinclude / target_include_directories
// search path every build config already sets up — NOT a relative
// "../include/zcode.h" path, which silently breaks the moment this file
// is vendored into a project with a different directory layout (this
// exact thing happened in the zcode Flutter wrapper — a real bug).
#include "zcode.h"
#include "payload.h"
#include "rs_ecc.h"
#include "render_svg.h"
#include "detect.h"
#include "polar_grid.h"
#include "pbkdf2.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

/* This exact mismatch — zcode.h's ZCODE_BIT_CAPACITY silently drifting
 * from polar_grid.h's actual ring/sector geometry — was a real bug this
 * project shipped with and caught by testing (every generate call failed
 * with ZCODE_ERR_PAYLOAD_TOO_BIG, because RS_DATA_LEN computed to 0).
 * This makes it a compile error instead of a runtime mystery. */
#if ZCODE_BIT_CAPACITY != (POLAR_RINGS * POLAR_SECTORS)
#error "ZCODE_BIT_CAPACITY (zcode.h) must equal POLAR_RINGS * POLAR_SECTORS (polar_grid.h)"
#endif

/* Parity budget: ZCODE_BIT_CAPACITY bits = 128 bytes total codeword.
 * 32 parity bytes (corrects up to 16 byte errors) leaves 96 data bytes,
 * comfortably more than PL_MAX_ENCODED_LEN (see payload.h) needs. */
#define RS_PARITY_LEN 32
#define RS_DATA_LEN   (ZCODE_BIT_CAPACITY / 8 - RS_PARITY_LEN)

static void bytes_to_bits(const uint8_t *bytes, size_t n_bytes, uint8_t *bits) {
    for (size_t i = 0; i < n_bytes; i++) {
        for (int b = 0; b < 8; b++) {
            bits[i * 8 + b] = (bytes[i] >> (7 - b)) & 1;
        }
    }
}

static void bits_to_bytes(const uint8_t *bits, size_t n_bytes, uint8_t *bytes) {
    for (size_t i = 0; i < n_bytes; i++) {
        uint8_t b = 0;
        for (int k = 0; k < 8; k++) b = (uint8_t)((b << 1) | (bits[i * 8 + k] & 1));
        bytes[i] = b;
    }
}

/* The real work: fields -> encoded payload -> RS-protected bitstream,
 * plus the cosmetic seed. Separated from SVG rendering so it can also be
 * reached directly by tests (see zcode_test_generate_bits below) without
 * needing an SVG rasterizer just to exercise the decode path. */
static zcode_status fields_to_bits(const pl_fields *fields,
                                    const uint8_t *app_secret, size_t app_secret_len,
                                    uint8_t *out_bits, uint64_t *out_seed) {
    uint8_t encoded[PL_MAX_ENCODED_LEN];
    size_t encoded_len = payload_encode(fields, app_secret, app_secret_len, encoded);
    if (encoded_len == 0) return ZCODE_ERR_INVALID_ARGS;
    if (encoded_len > RS_DATA_LEN) return ZCODE_ERR_PAYLOAD_TOO_BIG;

    /* Pad to RS_DATA_LEN with zeros (a fixed, known length) before RS
     * encoding — RS needs a fixed data_len, and payload_decode parses
     * forward from the start to find the real field boundaries, so the
     * trailing zero padding is simply never reached on decode. */
    uint8_t rs_input[RS_DATA_LEN];
    memset(rs_input, 0, RS_DATA_LEN);
    memcpy(rs_input, encoded, encoded_len);

    uint8_t codeword[RS_DATA_LEN + RS_PARITY_LEN];
    rs_encode(rs_input, RS_DATA_LEN, RS_PARITY_LEN, codeword);
    bytes_to_bits(codeword, sizeof(codeword), out_bits);

    if (out_seed) {
        /* Cosmetic seed = hash of the actual encoded payload (not the
         * padded codeword), so it's stable regardless of padding/RS
         * details and changes exactly when the payload changes, per the
         * design doc's "same payload -> same visual" requirement. */
        uint8_t seed_hash[32];
        extern void sha256(const uint8_t *data, size_t len, uint8_t out[32]); /* sha256.h */
        sha256(encoded, encoded_len, seed_hash);
        uint64_t seed = 0;
        for (int i = 0; i < 8; i++) seed = (seed << 8) | seed_hash[i];
        *out_seed = seed;
    }
    return ZCODE_OK;
}

static zcode_status render_from_fields(const pl_fields *fields,
                                        const uint8_t *app_secret, size_t app_secret_len,
                                        char *out_svg, size_t *out_svg_len) {
    uint8_t bits[ZCODE_BIT_CAPACITY];
    uint64_t seed;
    zcode_status st = fields_to_bits(fields, app_secret, app_secret_len, bits, &seed);
    if (st != ZCODE_OK) return st;

    size_t n = render_svg(bits, ZCODE_BIT_CAPACITY, seed, 900, out_svg, *out_svg_len);
    if (n == 0) return ZCODE_ERR_INVALID_ARGS; /* buffer too small */
    *out_svg_len = n;
    return ZCODE_OK;
}

/* ---- Test-only entry points (see tests/zcode_test.h) ---------------
 * Not part of the public zcode.h contract. Lets tests exercise the full
 * payload -> RS -> bits -> RS-decode -> payload-decode -> expiry/PIN
 * pipeline in pure C, without needing an SVG rasterizer just to get a
 * bitstream to decode. */
zcode_status zcode_test_generate_bits_permanent(
    const char *user_id, const uint8_t *app_secret, size_t app_secret_len,
    uint8_t *out_bits) {
    pl_fields f;
    memset(&f, 0, sizeof(f));
    f.type = ZCODE_TYPE_PERMANENT;
    size_t len = strlen(user_id);
    if (len > PL_MAX_USER_ID) len = PL_MAX_USER_ID;
    memcpy(f.user_id, user_id, len);
    f.user_id_len = (uint8_t)len;
    return fields_to_bits(&f, app_secret, app_secret_len, out_bits, NULL);
}

zcode_status zcode_test_generate_bits_temporary(
    const char *user_id, uint32_t expiry, const char *temp_pin,
    const uint8_t *app_secret, size_t app_secret_len,
    uint8_t *out_bits) {
    pl_fields f;
    memset(&f, 0, sizeof(f));
    f.type = ZCODE_TYPE_TEMPORARY;
    size_t len = strlen(user_id);
    if (len > PL_MAX_USER_ID) len = PL_MAX_USER_ID;
    memcpy(f.user_id, user_id, len);
    f.user_id_len = (uint8_t)len;
    f.expiry = expiry;
    if (temp_pin) {
        f.has_pin = 1;
        for (int i = 0; i < PL_SALT_LEN; i++) f.salt[i] = (uint8_t)rand();
        pbkdf2_hmac_sha256((const uint8_t *)temp_pin, strlen(temp_pin),
                            f.salt, PL_SALT_LEN, 10000, f.pin_hash, PL_PINHASH_LEN);
    }
    return fields_to_bits(&f, app_secret, app_secret_len, out_bits, NULL);
}

zcode_status zcode_generate_permanent(
    const char *user_id,
    const uint8_t *app_secret, size_t app_secret_len,
    char *out_svg, size_t *out_svg_len) {
    if (!user_id || !app_secret || !out_svg || !out_svg_len) return ZCODE_ERR_INVALID_ARGS;

    pl_fields f;
    memset(&f, 0, sizeof(f));
    f.type = ZCODE_TYPE_PERMANENT;
    size_t len = strlen(user_id);
    if (len > PL_MAX_USER_ID) len = PL_MAX_USER_ID; /* truncate, per zcode_payload.user_id's documented contract */
    memcpy(f.user_id, user_id, len);
    f.user_id_len = (uint8_t)len;

    return render_from_fields(&f, app_secret, app_secret_len, out_svg, out_svg_len);
}

zcode_status zcode_generate_temporary(
    const char *user_id,
    uint32_t expiry_unix_seconds,
    const char *temp_pin,
    const uint8_t *app_secret, size_t app_secret_len,
    char *out_svg, size_t *out_svg_len) {
    if (!user_id || !app_secret || !out_svg || !out_svg_len) return ZCODE_ERR_INVALID_ARGS;

    pl_fields f;
    memset(&f, 0, sizeof(f));
    f.type = ZCODE_TYPE_TEMPORARY;
    size_t len = strlen(user_id);
    if (len > PL_MAX_USER_ID) len = PL_MAX_USER_ID;
    memcpy(f.user_id, user_id, len);
    f.user_id_len = (uint8_t)len;
    f.expiry = expiry_unix_seconds;

    if (temp_pin) {
        f.has_pin = 1;
        /* A real implementation needs a CSPRNG here (e.g. the platform's
         * arc4random/getrandom, or libsodium's randombytes); rand() is
         * NOT acceptable for a security-relevant salt in production.
         * Flagged clearly rather than silently shipped: see README. */
        for (int i = 0; i < PL_SALT_LEN; i++) f.salt[i] = (uint8_t)rand();
        pbkdf2_hmac_sha256((const uint8_t *)temp_pin, strlen(temp_pin),
                            f.salt, PL_SALT_LEN, 10000, f.pin_hash, PL_PINHASH_LEN);
    }

    return render_from_fields(&f, app_secret, app_secret_len, out_svg, out_svg_len);
}

zcode_status zcode_decode_payload_bits(
    const uint8_t *bits,
    const uint8_t *app_secret, size_t app_secret_len,
    uint32_t current_time_unix_seconds,
    const char *entered_pin,
    zcode_payload *out_payload) {
    if (!bits || !app_secret || !out_payload) return ZCODE_ERR_INVALID_ARGS;

    uint8_t codeword[RS_DATA_LEN + RS_PARITY_LEN];
    bits_to_bytes(bits, sizeof(codeword), codeword);

    int corrected = rs_decode(codeword, RS_DATA_LEN, RS_PARITY_LEN);
    if (corrected < 0) return ZCODE_ERR_UNRECOVERABLE;

    pl_fields f;
    zcode_status st = payload_decode(codeword, RS_DATA_LEN, app_secret, app_secret_len, &f);
    if (st != ZCODE_OK) return st;

    out_payload->type = f.type;
    memcpy(out_payload->user_id, f.user_id, f.user_id_len);
    out_payload->user_id[f.user_id_len] = '\0';
    out_payload->expiry = f.expiry;
    out_payload->has_pin = f.has_pin;

    if (f.type == ZCODE_TYPE_PERMANENT) return ZCODE_OK;

    /* TEMPORARY */
    const uint32_t CLOCK_SKEW_TOLERANCE = 60; /* seconds; make this a parameter if callers need it configurable */
    if (current_time_unix_seconds > f.expiry + CLOCK_SKEW_TOLERANCE) {
        return ZCODE_ERR_EXPIRED;
    }

    if (f.has_pin) {
        if (!entered_pin) return ZCODE_NEEDS_PIN;

        uint8_t candidate[PL_PINHASH_LEN];
        pbkdf2_hmac_sha256((const uint8_t *)entered_pin, strlen(entered_pin),
                            f.salt, PL_SALT_LEN, 10000, candidate, PL_PINHASH_LEN);

        /* Constant-time comparison — avoids a timing side-channel on PIN
         * validation (see design doc §3). */
        uint8_t diff = 0;
        for (int i = 0; i < PL_PINHASH_LEN; i++) diff |= (uint8_t)(candidate[i] ^ f.pin_hash[i]);
        if (diff != 0) return ZCODE_ERR_WRONG_PIN;
    }

    return ZCODE_OK;
}

static void set_geometry(zcode_geometry *g, const detect_candidate *c) {
    if (!g) return;
    g->found = 1;
    g->center_x = c->cx;
    g->center_y = c->cy;
    g->axis_a = c->axis_a;
    g->axis_b = c->axis_b;
    g->angle = c->angle;
    g->radius = sqrtf(c->axis_a * c->axis_b);
}

/* Outcomes that mean "this WAS a valid zCode" — even though the caller may
 * not be able to accept it yet (expired, needs a PIN, ...). Anything else
 * (Reed-Solomon failure, checksum mismatch) means the guess at rotation or
 * mirroring was wrong, or the read was too noisy: try the next one. */
static int is_real_code(zcode_status st) {
    return st == ZCODE_OK || st == ZCODE_NEEDS_PIN || st == ZCODE_ERR_EXPIRED ||
           st == ZCODE_ERR_WRONG_PIN || st == ZCODE_ERR_TAMPERED;
}

zcode_status zcode_verify_image(
    const uint8_t *pixels, int width, int height,
    const uint8_t *app_secret, size_t app_secret_len,
    uint32_t current_time_unix_seconds,
    const char *entered_pin,
    zcode_payload *out_payload,
    zcode_geometry *out_geometry) {
    if (out_geometry) out_geometry->found = 0;
    if (!pixels || !app_secret || !out_payload || width <= 0 || height <= 0) return ZCODE_ERR_INVALID_ARGS;

    detect_candidate cands[DETECT_MAX_CANDIDATES];
    int nc = detect_find_candidates(pixels, width, height, cands, DETECT_MAX_CANDIDATES);
    if (nc == 0) return ZCODE_ERR_NOT_DECODABLE;

    /* The rotation is only known modulo two sectors and the viewing
     * handedness is ambiguous, so try every shift under both mirror
     * hypotheses. This is safe: a wrong guess has to survive Reed-Solomon
     * (about 2^-61 chance on random data), then a CRC-32, then a
     * truncated HMAC. */
    for (int ci = 0; ci < nc; ci++) {
        for (int mirror = 0; mirror < 2; mirror++) {
            uint8_t base[ZCODE_BIT_CAPACITY], bits[ZCODE_BIT_CAPACITY];
            if (!detect_sample_modules(pixels, width, height, &cands[ci], mirror, base)) continue;
            for (int shift = 0; shift < POLAR_SECTORS; shift++) {
                for (int ring = 0; ring < POLAR_RINGS; ring++)
                    for (int sec = 0; sec < POLAR_SECTORS; sec++)
                        bits[polar_bit_index(ring, sec)] =
                            base[polar_bit_index(ring, (sec + shift) % POLAR_SECTORS)];
                zcode_status st = zcode_decode_payload_bits(bits, app_secret, app_secret_len,
                                                            current_time_unix_seconds, entered_pin, out_payload);
                if (is_real_code(st)) {
                    set_geometry(out_geometry, &cands[ci]);
                    return st;
                }
            }
        }
    }

    /* A target with the right structure was found, but nothing decoded:
     * too blurry, partly out of frame, too small, or not ours. Report where
     * it is so a tracker can still show it. */
    set_geometry(out_geometry, &cands[0]);
    return ZCODE_ERR_UNRECOVERABLE;
}

const char *zcode_status_string(zcode_status status) {
    switch (status) {
        case ZCODE_OK: return "OK";
        case ZCODE_NEEDS_PIN: return "NEEDS_PIN";
        case ZCODE_ERR_NOT_DECODABLE: return "ERR_NOT_DECODABLE";
        case ZCODE_ERR_UNRECOVERABLE: return "ERR_UNRECOVERABLE";
        case ZCODE_ERR_CHECKSUM: return "ERR_CHECKSUM";
        case ZCODE_ERR_TAMPERED: return "ERR_TAMPERED";
        case ZCODE_ERR_EXPIRED: return "ERR_EXPIRED";
        case ZCODE_ERR_WRONG_PIN: return "ERR_WRONG_PIN";
        case ZCODE_ERR_INVALID_ARGS: return "ERR_INVALID_ARGS";
        case ZCODE_ERR_OUT_OF_MEMORY: return "ERR_OUT_OF_MEMORY";
        case ZCODE_ERR_PAYLOAD_TOO_BIG: return "ERR_PAYLOAD_TOO_BIG";
        default: return "UNKNOWN_STATUS";
    }
}
