#ifndef ZCODE_POLAR_GRID_H
#define ZCODE_POLAR_GRID_H

/* Circular grid geometry, normalized to a unit circle (radius 1.0) —
 * render_svg.c scales this to actual pixel size, detect.c scales the
 * other way when sampling. Keeping both in one shared header is
 * deliberate: the encoder and decoder MUST agree on this geometry
 * exactly, so there is exactly one place it's defined.
 *
 *   r 0.00 - 0.12   bullseye: solid filled center dot
 *   r 0.12 - 0.18   bullseye ring: a dark annulus (the "target" look)
 *   r 0.18 - 0.22   quiet gap (white)
 *   r 0.22 - 0.26   timing ring: POLAR_SECTORS alternating wedges —
 *                   gives the decoder its rotation reference, since a
 *                   circular code has no inherent "up" the way a QR
 *                   corner finder does
 *   r 0.26 - 0.30   quiet gap (white)
 *   r 0.30 - 0.95   POLAR_RINGS data rings x POLAR_SECTORS sectors each
 *                   = POLAR_RINGS * POLAR_SECTORS data modules
 *   r 0.95 - 1.00   outer quiet zone
 */

#define POLAR_RINGS   16
#define POLAR_SECTORS 64
/* POLAR_RINGS * POLAR_SECTORS must equal ZCODE_BIT_CAPACITY in zcode.h */

#define POLAR_BULLSEYE_R        0.12
#define POLAR_BULLSEYE_RING_R   0.18
#define POLAR_TIMING_INNER_R    0.22
#define POLAR_TIMING_OUTER_R    0.26
#define POLAR_DATA_INNER_R      0.30
#define POLAR_DATA_OUTER_R      0.95
#define POLAR_OUTER_R           1.00

/* Data module (ring, sector) -> flat bit index, and back. Ring 0 is the
 * innermost data ring (just outside the timing ring's quiet gap). */
static inline int polar_bit_index(int ring, int sector) {
    return ring * POLAR_SECTORS + sector;
}

#endif
