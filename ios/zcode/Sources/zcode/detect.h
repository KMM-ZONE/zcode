#ifndef ZCODE_DETECT_H
#define ZCODE_DETECT_H

#include <stdint.h>
#include "zcode.h"

/* See the big caveat in zcode.h and README.md: this is a first-pass
 * implementation, verified only against clean, synthetically-rasterized
 * renders of this project's own encoder (see tests/golden_test.c and
 * tests/image_roundtrip_test.py) — NOT against a real camera photo.
 * Perspective distortion, uneven lighting, motion blur, and a code that
 * isn't close to centered/upright in frame are all realistic camera
 * conditions this has not been tested against. */
int detect_bits_from_grayscale(const uint8_t *pixels, int width, int height,
                                uint8_t *out_bits /* POLAR_RINGS*POLAR_SECTORS entries */,
                                zcode_geometry *out_geometry /* may be NULL */);

#endif
