#ifndef ZCODE_RENDER_SVG_H
#define ZCODE_RENDER_SVG_H

#include <stdint.h>
#include <stddef.h>

/* Renders bits[0..ZCODE_BIT_CAPACITY) (see polar_grid.h for the ring/
 * sector layout) plus the fixed bullseye/timing structural patterns into
 * an SVG document, written into out (caller-sized buffer). seed drives
 * the purely cosmetic waviness layer (see design doc §4) — it carries no
 * information and does not affect what a decoder reads.
 *
 * Returns the number of bytes written (excluding NUL), or 0 if out_cap
 * was too small.
 */
size_t render_svg(const uint8_t *bits, int bit_count,
                   uint64_t cosmetic_seed,
                   int pixel_size,
                   char *out, size_t out_cap);

#endif
