/*
 * zcode.h — public C ABI for zcode-core.
 *
 * This is the ONE contract every language binding (Node N-API, Dart FFI,
 * JNI, Swift) wraps. Keep it stable; everything else in the core is free
 * to change behind it.
 *
 * Build status (see README.md for the full breakdown):
 *   - Payload encode/decode, checksum, HMAC, PBKDF2, Reed-Solomon ECC,
 *     and SVG rendering: implemented and self-tested in this sandbox
 *     (tests/golden_test.c round-trips every path, including intentional
 *     corruption to prove RS recovery).
 *   - zcode_verify_image(): finds a code in a grayscale image under
 *     perspective (viewing angle), rotation, off-center placement and
 *     clutter. Tested against SYNTHETIC camera views (pinhole projection,
 *     blur, noise, lighting, real photographs as backgrounds) — see
 *     tests/perspective_test.py for exactly what that does and does not
 *     cover. NOT tested against an actual camera: no lens distortion,
 *     motion blur, rolling shutter or screen moire.
 */

#ifndef ZCODE_H
#define ZCODE_H

#include <stdint.h>
#include <stddef.h>

/* Export/visibility marker for every public function below.
 *
 * Two real, separate problems this solves — both would have hit the
 * Flutter wrapper on its first release build:
 *  - iOS/macOS: C sources get compiled straight into the app (no separate
 *    dylib) and Dart finds them via DynamicLibrary.process().lookup().
 *    The linker can't see that lookup, so a RELEASE build dead-strips any
 *    function nothing in native code references, and lookup then fails at
 *    runtime with "symbol not found". `used` + default visibility
 *    prevent that.
 *  - Windows: a DLL exports nothing unless told to. __declspec(dllexport)
 *    makes these symbols visible to DynamicLibrary.open().
 */
#if defined(_WIN32)
#  define ZCODE_API __declspec(dllexport)
#else
#  define ZCODE_API __attribute__((visibility("default"))) __attribute__((used))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Result / status codes --------------------------------------- */

typedef enum {
    ZCODE_OK                 = 0,
    ZCODE_NEEDS_PIN           = 1,  /* valid, but caller must supply enteredPin and call verify again */
    ZCODE_ERR_NOT_DECODABLE   = -1, /* couldn't locate/sample a zCode in the image */
    ZCODE_ERR_UNRECOVERABLE   = -2, /* Reed-Solomon couldn't correct the errors */
    ZCODE_ERR_CHECKSUM        = -3, /* CRC32 mismatch — corruption */
    ZCODE_ERR_TAMPERED        = -4, /* HMAC auth tag mismatch — not corruption, not trusted */
    ZCODE_ERR_EXPIRED         = -5,
    ZCODE_ERR_WRONG_PIN       = -6,
    ZCODE_ERR_INVALID_ARGS    = -7,
    ZCODE_ERR_OUT_OF_MEMORY   = -8,
    ZCODE_ERR_PAYLOAD_TOO_BIG = -9  /* userId (+ PIN fields) don't fit the grid's bit budget */
} zcode_status;

typedef enum {
    ZCODE_TYPE_PERMANENT = 0,
    ZCODE_TYPE_TEMPORARY = 1
} zcode_type;

/* ---- Decoded payload (output of a successful verify) -------------- */

typedef struct {
    zcode_type type;
    char       user_id[64];   /* NUL-terminated; truncated if longer, see zcode_generate_* */
    uint32_t   expiry;        /* unix seconds; 0 / unused for PERMANENT */
    int        has_pin;       /* 0 or 1; only meaningful for TEMPORARY */
} zcode_payload;

/* ---- Where the detector found the code (for a tracking overlay) ----
 *
 * In PIXELS of the input image (the caller knows its own width/height).
 * `found` is 1 only when the detector located something that passed its
 * zCode structure check (dark disc, white gap, ring of ~64 alternating
 * dashes, plausible data) — NOT merely "a dark region": random scenery is
 * rejected, so a tracker driven by this doesn't wander. It is also 1 when
 * a code was located but couldn't be decoded or was rejected (expired,
 * wrong PIN, ...), so a tracker can show "a code is HERE" independent of
 * validity. 0 means nothing code-like was found; other fields are then
 * meaningless.
 *
 * The outline is the image of the code's outer circle. Viewed at an angle
 * that is an ellipse: center, semi-axes (axis_a >= axis_b) and the angle
 * of the major axis from +x in radians (image y points down). `radius` is
 * the geometric mean sqrt(axis_a * axis_b), for callers that just want a
 * circle. */
typedef struct {
    int   found;
    float center_x;
    float center_y;
    float radius;
    float axis_a;
    float axis_b;
    float angle;
} zcode_geometry;

/* ---- Generation ----------------------------------------------------
 *
 * Both functions render an SVG (circular "fingerprint" visual, data layer
 * + cosmetic layer per the design doc) into a caller-allocated buffer.
 * SVG was chosen over a raster format for this first delivery: it's
 * trivially correct to produce and inspect by eye, and any platform can
 * rasterize it to PNG/bitmap itself if needed (Flutter: flutter_svg or
 * a WebView; Node: a headless-SVG-to-PNG library; native apps: their
 * platform's own SVG renderer). A direct PNG/RGBA raster path is a
 * reasonable follow-up once the format itself is validated.
 *
 * out_svg: caller-provided buffer. out_svg_len: its capacity in, and the
 * actual length written out (excluding NUL) on ZCODE_OK.
 *
 * app_secret / app_secret_len: the HMAC key (see zcode.h's top comment
 * and the design doc's §3 for the honest limitation of an on-device key).
 */
ZCODE_API zcode_status zcode_generate_permanent(
    const char *user_id,
    const uint8_t *app_secret, size_t app_secret_len,
    char *out_svg, size_t *out_svg_len);

ZCODE_API zcode_status zcode_generate_temporary(
    const char *user_id,
    uint32_t expiry_unix_seconds,
    const char *temp_pin,          /* NULL if no PIN required */
    const uint8_t *app_secret, size_t app_secret_len,
    char *out_svg, size_t *out_svg_len);

/* ---- Decoding / verification ---------------------------------------
 *
 * Two tiers, deliberately separate — see the README for why:
 *
 *   zcode_decode_payload_bits(): takes an already-aligned bit array (the
 *   output of a detector, or of your own test harness) and runs the
 *   fully-tested pipeline: Reed-Solomon correction, checksum, HMAC,
 *   payload decode, expiry/PIN logic. This is the part I can vouch for.
 *
 *   zcode_verify_image(): takes a raw 8-bit grayscale image buffer,
 *   finds the code (any rotation, viewed at an angle), samples the bits,
 *   and calls the above — trying every possible rotation, since the
 *   Reed-Solomon / CRC / HMAC checks make a wrong guess unable to pass.
 *   There is deliberately no separate "detect only" call: with rotation
 *   unknown there is no single set of bits to return.
 */

#define ZCODE_BIT_CAPACITY 1024  /* must equal polar_grid.h's POLAR_RINGS * POLAR_SECTORS (16*64) */

ZCODE_API zcode_status zcode_decode_payload_bits(
    const uint8_t *bits /* ZCODE_BIT_CAPACITY entries, each 0 or 1 */,
    const uint8_t *app_secret, size_t app_secret_len,
    uint32_t current_time_unix_seconds,
    const char *entered_pin,  /* NULL if not supplied yet */
    zcode_payload *out_payload);

ZCODE_API zcode_status zcode_verify_image(
    const uint8_t *pixels, int width, int height,
    const uint8_t *app_secret, size_t app_secret_len,
    uint32_t current_time_unix_seconds,
    const char *entered_pin,
    zcode_payload *out_payload,
    zcode_geometry *out_geometry /* may be NULL; found=1 whenever a zCode-structured target was located, even if decode then failed */);

/* ---- Human-readable status, for logging/debugging in bindings ---- */
ZCODE_API const char *zcode_status_string(zcode_status status);

#ifdef __cplusplus
}
#endif

#endif /* ZCODE_H */
