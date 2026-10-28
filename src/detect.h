#ifndef ZCODE_DETECT_H
#define ZCODE_DETECT_H

#include <stdint.h>
#include "zcode.h"

/* ---------------------------------------------------------------------
 * Image-based zCode detection: finds a code in a grayscale image under
 * perspective (viewed at an angle), in-plane rotation, off-center
 * placement and clutter, and samples its module grid.
 *
 * Pipeline (see detect.c for the reasoning behind each stage):
 *   1. Seed on solid dark discs (the bullseye) via a distance transform.
 *   2. Verify each seed really is a zCode: dark disc -> white gap -> a
 *      ring of ~64 alternating dashes -> roughly half-dark data. Anything
 *      else (faces, text, shadows, dark furniture) is rejected, so a
 *      tracker driven by this does not wander onto random dark regions.
 *   3. Recover the plane-to-image homography: the disc's edge (fitted as
 *      an ellipse) fixes most of it; the remaining tilt is found by
 *      searching for the one under which the code's outer edge and the
 *      disc's edge both line up with the image. Probes only radii near the
 *      two edges, so a dark background beyond the code can't mislead it.
 *   4. Recover rotation from the timing ring; the CALLER then tries all
 *      64 sector shifts and both mirror senses against the Reed-Solomon /
 *      CRC / HMAC check. A wrong guess cannot pass it.
 * ------------------------------------------------------------------- */

#define DETECT_MAX_CANDIDATES 4

typedef struct {
    /* code plane (x, y, 1) -> image pixels, row-major 3x3, homogeneous.
     * Code plane units: the code's outer edge is radius 1.0 (polar_grid.h);
     * x/y follow the SVG renderer's convention (y down, angles clockwise). */
    double H[9];

    double score;           /* higher = more convincingly a zCode */

    /* Outline of the code (the image of the radius-1.0 circle) as an
     * ellipse, for drawing a tracker: center, semi-axes (a >= b), and the
     * angle of the major axis from +x, radians. */
    float  cx, cy, axis_a, axis_b, angle;
} detect_candidate;

/* Finds up to max_out candidate codes, best first. Returns the count
 * (0 = nothing code-like in the image). */
int detect_find_candidates(const uint8_t *pixels, int width, int height,
                           detect_candidate *out, int max_out);

/* Samples the POLAR_RINGS x POLAR_SECTORS module grid for a candidate
 * under one mirror hypothesis (0 or 1), at the rotation phase estimated
 * from the timing ring. Output is POLAR_RINGS*POLAR_SECTORS bits in
 * polar_bit_index() order, with sector 0 at the estimated phase.
 *
 * The phase is only known modulo two sectors, so the true sector 0 may be
 * any of 64 shifts away: bits[ring*64 + s] of the TRUE code equals
 * out_bits[ring*64 + (s + shift) % 64] for some shift in 0..63. The
 * caller tries all of them.
 *
 * Returns 1 on success, 0 if the grid could not be sampled. */
int detect_sample_modules(const uint8_t *pixels, int width, int height,
                          const detect_candidate *cand, int mirror,
                          uint8_t *out_bits);

#endif
