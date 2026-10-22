#include "render_svg.h"
#include "polar_grid.h"
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#define TAU 6.283185307179586

typedef struct { char *buf; size_t cap; size_t len; int overflow; } sb;

static void sb_append(sb *s, const char *fmt, ...) {
    if (s->overflow) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(s->buf + s->len, s->cap - s->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= s->cap - s->len) { s->overflow = 1; return; }
    s->len += (size_t)n;
}

static void point_at(double cx, double cy, double r, double angle, double *x, double *y) {
    *x = cx + r * cos(angle);
    *y = cy + r * sin(angle);
}

/* Appends one annulus-sector wedge path, filled, no stroke. */
static void append_wedge(sb *s, double cx, double cy, double r_inner, double r_outer,
                          double a_start, double a_end, const char *fill) {
    double x1, y1, x2, y2, x3, y3, x4, y4;
    point_at(cx, cy, r_inner, a_start, &x1, &y1);
    point_at(cx, cy, r_outer, a_start, &x2, &y2);
    point_at(cx, cy, r_outer, a_end,   &x3, &y3);
    point_at(cx, cy, r_inner, a_end,   &x4, &y4);
    /* Angular width per sector (2*PI/POLAR_SECTORS) is always < PI, so the
     * large-arc-flag is always 0 for a single wedge. */
    sb_append(s,
        "<path d=\"M%.3f,%.3f L%.3f,%.3f A%.3f,%.3f 0 0 1 %.3f,%.3f "
        "L%.3f,%.3f A%.3f,%.3f 0 0 0 %.3f,%.3f Z\" fill=\"%s\"/>\n",
        x1, y1, x2, y2, r_outer, r_outer, x3, y3, x4, y4, r_inner, r_inner, x1, y1, fill);
}

size_t render_svg(const uint8_t *bits, int bit_count,
                   uint64_t cosmetic_seed,
                   int pixel_size,
                   char *out, size_t out_cap) {
    if (bit_count != POLAR_RINGS * POLAR_SECTORS) return 0;
    // The cosmetic ridge layer this seed drove (three thin wavy rings
    // outside the data area) was cut after reviewing real rendered
    // output — visually unnecessary clutter, not adding to the
    // fingerprint look. Kept as a parameter rather than removed from the
    // signature, in case a different cosmetic treatment is wanted later;
    // it does nothing right now.
    (void)cosmetic_seed;

    sb s = { out, out_cap, 0, 0 };
    double cx = pixel_size / 2.0, cy = pixel_size / 2.0;
    double scale = pixel_size / 2.0;

    sb_append(&s,
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" "
        "viewBox=\"0 0 %d %d\">\n"
        "<rect width=\"%d\" height=\"%d\" fill=\"white\"/>\n",
        pixel_size, pixel_size, pixel_size, pixel_size, pixel_size, pixel_size);

    /* Bullseye: solid center dot + ring (drawn as a thick-stroked circle). */
    sb_append(&s, "<circle cx=\"%.3f\" cy=\"%.3f\" r=\"%.3f\" fill=\"black\"/>\n",
               cx, cy, POLAR_BULLSEYE_R * scale);
    double ring_mid = (POLAR_BULLSEYE_R + POLAR_BULLSEYE_RING_R) / 2.0 * scale;
    double ring_w = (POLAR_BULLSEYE_RING_R - POLAR_BULLSEYE_R) * scale;
    sb_append(&s,
        "<circle cx=\"%.3f\" cy=\"%.3f\" r=\"%.3f\" fill=\"none\" stroke=\"black\" stroke-width=\"%.3f\"/>\n",
        cx, cy, ring_mid, ring_w);

    /* Timing ring: alternating wedges, fixed pattern (even sector = black). */
    for (int sec = 0; sec < POLAR_SECTORS; sec++) {
        if (sec % 2 != 0) continue;
        double a0 = TAU * sec / POLAR_SECTORS;
        double a1 = TAU * (sec + 1) / POLAR_SECTORS;
        append_wedge(&s, cx, cy, POLAR_TIMING_INNER_R * scale, POLAR_TIMING_OUTER_R * scale, a0, a1, "black");
    }

    /* Data rings. */
    double ring_thickness = (POLAR_DATA_OUTER_R - POLAR_DATA_INNER_R) / POLAR_RINGS;
    for (int ring = 0; ring < POLAR_RINGS; ring++) {
        double r_in = (POLAR_DATA_INNER_R + ring * ring_thickness) * scale;
        double r_out = (POLAR_DATA_INNER_R + (ring + 1) * ring_thickness) * scale;
        for (int sec = 0; sec < POLAR_SECTORS; sec++) {
            int idx = polar_bit_index(ring, sec);
            if (!bits[idx]) continue;
            double a0 = TAU * sec / POLAR_SECTORS;
            double a1 = TAU * (sec + 1) / POLAR_SECTORS;
            append_wedge(&s, cx, cy, r_in, r_out, a0, a1, "black");
        }
    }

    sb_append(&s, "</svg>\n");

    if (s.overflow) return 0;
    return s.len;
}
