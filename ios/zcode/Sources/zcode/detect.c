/* First-pass detector. See detect.h and zcode.h for the honest scope
 * statement — this has only been tested against clean, synthetically
 * rasterized renders of this project's own encoder (zero rotation, no
 * perspective), not a real photo. What it does NOT yet do, clearly
 * flagged rather than silently assumed away:
 *   - rotation correction (assumes the code is presented upright; the
 *     timing ring is rendered with exactly this in mind for a future
 *     version to use as a rotation reference, but this version doesn't)
 *   - perspective/skew correction
 *   - adaptive lighting compensation beyond a single global threshold
 *
 * What it DOES now do, verified against real rasterized images (see
 * README.md "Verification"): find_center() does a coarse search for the
 * bullseye rather than assuming it's the image center, which recovered a
 * real test case where the code sat ~5% of the frame off-center. The
 * search window and step count are untuned guesses, not measured limits
 * — treat "how far off-center this actually tolerates" as unknown until
 * tested against more than the one offset this was built against.
 */

#include "detect.h"
#include "polar_grid.h"
#include <math.h>
#include <stdlib.h>

#define TAU 6.283185307179586

static uint8_t pixel_at(const uint8_t *pixels, int width, int height, int x, int y) {
    if (x < 0 || y < 0 || x >= width || y >= height) return 255; /* treat out-of-frame as white */
    return pixels[y * width + x];
}

/* Otsu's method: standard, deterministic global threshold selection —
 * well-specified, not a heuristic guess. */
static int otsu_threshold(const uint8_t *pixels, int width, int height) {
    long hist[256] = {0};
    long total = (long)width * height;
    for (long i = 0; i < total; i++) hist[pixels[i]]++;

    double sum_all = 0;
    for (int t = 0; t < 256; t++) sum_all += t * (double)hist[t];

    double sum_bg = 0;
    long weight_bg = 0;
    double best_var = -1;
    int best_t = 127;

    for (int t = 0; t < 256; t++) {
        weight_bg += hist[t];
        if (weight_bg == 0) continue;
        long weight_fg = total - weight_bg;
        if (weight_fg == 0) break;

        sum_bg += t * (double)hist[t];
        double mean_bg = sum_bg / weight_bg;
        double mean_fg = (sum_all - sum_bg) / weight_fg;

        double between_var = (double)weight_bg * (double)weight_fg * (mean_bg - mean_fg) * (mean_bg - mean_fg);
        if (between_var > best_var) {
            best_var = between_var;
            best_t = t;
        }
    }
    return best_t;
}

/* Estimates scale from the solid bullseye disc's measured radius, not
 * the outer boundary. This matters more than it might look: the outer
 * boundary is a thin, sparse ring of dashes/cosmetic strokes, and even
 * mild blur softens its edge enough to bias "last dark pixel" inward by
 * several percent — which doesn't sound like much, but a uniform ~6%
 * scale underestimate shifts outer-ring sample points by MORE than one
 * ring's thickness (ring thickness is ~4% of scale; see polar_grid.h),
 * misreading entire rings. The bullseye is a large solid disc, so its
 * edge stays sharp and well-localized even under real blur, and a scan
 * along any single angle needs only "first light pixel after a
 * contiguous dark run from the center" rather than noisy averaging.
 */
static double estimate_scale(const uint8_t *pixels, int width, int height,
                              double cx, double cy, int threshold) {
    const int n_angles = 16;
    double total_r = 0;
    int counted = 0;
    double max_r = (width < height ? width : height) / 2.0;

    for (int a = 0; a < n_angles; a++) {
        double angle = TAU * a / n_angles;
        double dx = cos(angle), dy = sin(angle);
        double disc_r = 0;
        /* The solid disc (0..POLAR_BULLSEYE_R) touches the bullseye ring
         * (POLAR_BULLSEYE_R..POLAR_BULLSEYE_RING_R) with no gap between
         * them, so a "contiguous dark run from center" scan measures
         * through both — this naturally lands at POLAR_BULLSEYE_RING_R,
         * not POLAR_BULLSEYE_R alone. */
        for (double r = 0; r < max_r * POLAR_BULLSEYE_RING_R * 2.0; r += 0.5) {
            int x = (int)lround(cx + dx * r);
            int y = (int)lround(cy + dy * r);
            if (pixel_at(pixels, width, height, x, y) < threshold) {
                disc_r = r;
            } else if (disc_r > 2) {
                break; /* left the contiguous dark region */
            }
        }
        if (disc_r > 2) {
            total_r += disc_r;
            counted++;
        }
    }
    if (counted < n_angles / 2) return 0; /* bullseye not reliably found */
    return (total_r / counted) / POLAR_BULLSEYE_RING_R;
}

/* Measures the contiguous dark disc from a candidate center, same scan
 * as estimate_scale, but also returns a quality score (how consistent
 * the radius is across angles) so find_center() can compare candidates:
 * the true bullseye center gives a large, round, consistent disc; an
 * off-center guess gives either no disc or one that's lopsided. */
static double measure_disc(const uint8_t *pixels, int width, int height,
                            double cx, double cy, int threshold, double *out_quality) {
    const int n_angles = 12;
    double max_r = (width < height ? width : height) / 2.0;
    double radii[12];
    int counted = 0;
    double sum = 0;

    for (int a = 0; a < n_angles; a++) {
        double angle = TAU * a / n_angles;
        double dx = cos(angle), dy = sin(angle);
        double disc_r = 0;
        for (double r = 0; r < max_r * POLAR_BULLSEYE_RING_R * 2.0; r += 1.0) {
            int x = (int)lround(cx + dx * r);
            int y = (int)lround(cy + dy * r);
            if (pixel_at(pixels, width, height, x, y) < threshold) disc_r = r;
            else if (disc_r > 2) break;
        }
        radii[a] = disc_r;
        if (disc_r > 2) { sum += disc_r; counted++; }
    }
    if (counted < n_angles) { *out_quality = -1; return 0; } /* require ALL angles to see a disc */

    double mean = sum / counted;
    double variance = 0;
    for (int a = 0; a < n_angles; a++) variance += (radii[a] - mean) * (radii[a] - mean);
    variance /= counted;
    double stddev = sqrt(variance);

    /* Reward a large, consistent disc; penalize size inconsistency (an
     * off-center guess clips the disc unevenly across angles — a ray
     * toward true-center travels further than one away from it). This
     * must be stddev, not variance: variance is in px^2 and swamped the
     * mean (px) for any off-center-but-real candidate, so the search was
     * preferring small, tight, WRONG discs (e.g. a stray dark region
     * elsewhere in the pattern) over a large, correctly-located-but-
     * slightly-off real one — exactly backwards from what's needed for
     * coarse-to-fine refinement to converge correctly. */
    *out_quality = mean - 2.0 * stddev;
    return mean;
}

/* Coarse grid search for the bullseye center. Deliberately simple (fixed
 * step, single pass, no refinement) — a real version would likely want
 * a coarse-to-fine search or a proper blob detector; this is a first
 * improvement over "assume image center," not a finished solution. */
static void find_center(const uint8_t *pixels, int width, int height, int threshold,
                         double *best_cx, double *best_cy) {
    double cx = width / 2.0, cy = height / 2.0;
    double search_radius = (width < height ? width : height) * 0.25;
    const int steps = 9; /* steps x steps grid per pass, including center */
    /* Coarse-to-fine: one pass alone leaves up to half a grid step of
     * error, which can exceed a ring's thickness (~4% of scale) and
     * throw off every subsequent bit sample. Each pass narrows the
     * window onto the previous best candidate instead of searching the
     * whole range at fine resolution (which would need far more than
     * steps^2 candidates for the same precision). */
    const int passes = 4;

    for (int pass = 0; pass < passes; pass++) {
        double best_quality = -1e18;
        double pass_best_cx = cx, pass_best_cy = cy;

        for (int iy = 0; iy < steps; iy++) {
            double ccy = cy - search_radius + 2.0 * search_radius * iy / (steps - 1);
            for (int ix = 0; ix < steps; ix++) {
                double ccx = cx - search_radius + 2.0 * search_radius * ix / (steps - 1);
                double quality;
                measure_disc(pixels, width, height, ccx, ccy, threshold, &quality);
                if (quality > best_quality) {
                    best_quality = quality;
                    pass_best_cx = ccx;
                    pass_best_cy = ccy;
                }
            }
        }

        cx = pass_best_cx;
        cy = pass_best_cy;
        search_radius /= (steps - 1) / 2.0; /* shrink to roughly one previous grid step */
    }

    *best_cx = cx;
    *best_cy = cy;
}

/* Average brightness over a small patch, to be a little more robust to a
 * single noisy pixel than point-sampling. */
static double sample_patch(const uint8_t *pixels, int width, int height, double x, double y, double radius) {
    double sum = 0;
    int count = 0;
    int ir = (int)ceil(radius);
    for (int dy = -ir; dy <= ir; dy++) {
        for (int dx = -ir; dx <= ir; dx++) {
            if (dx*dx + dy*dy > ir*ir) continue;
            sum += pixel_at(pixels, width, height, (int)lround(x) + dx, (int)lround(y) + dy);
            count++;
        }
    }
    return count ? sum / count : 255;
}

int detect_bits_from_grayscale(const uint8_t *pixels, int width, int height, uint8_t *out_bits,
                                zcode_geometry *out_geometry) {
    if (out_geometry) out_geometry->found = 0;
    if (width <= 0 || height <= 0) return -1;

    int threshold = otsu_threshold(pixels, width, height);

    double cx, cy;
    find_center(pixels, width, height, threshold, &cx, &cy);

    double scale = estimate_scale(pixels, width, height, cx, cy, threshold);
    if (scale < 10) return -1; /* too small / nothing found to be worth sampling */

    /* A bullseye was located — report where BEFORE sampling/decoding, so a
     * tracking overlay can show "a code is here" even if everything after
     * this point fails. `scale` is the pixel radius of the unit circle
     * (polar_grid.h), i.e. the code's outer edge. */
    if (out_geometry) {
        out_geometry->found = 1;
        out_geometry->center_x = (float)cx;
        out_geometry->center_y = (float)cy;
        out_geometry->radius = (float)(scale * POLAR_OUTER_R);
    }

    double ring_thickness = (POLAR_DATA_OUTER_R - POLAR_DATA_INNER_R) / POLAR_RINGS;
    double patch_radius = (ring_thickness * scale) * 0.3; /* stay well inside each module */

    for (int ring = 0; ring < POLAR_RINGS; ring++) {
        double r_mid = (POLAR_DATA_INNER_R + (ring + 0.5) * ring_thickness) * scale;
        for (int sec = 0; sec < POLAR_SECTORS; sec++) {
            double a_mid = TAU * (sec + 0.5) / POLAR_SECTORS;
            double x = cx + r_mid * cos(a_mid);
            double y = cy + r_mid * sin(a_mid);
            double brightness = sample_patch(pixels, width, height, x, y, patch_radius);
            out_bits[polar_bit_index(ring, sec)] = (brightness < threshold) ? 1 : 0;
        }
    }

    return 0;
}
