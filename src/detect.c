/* detect.c — perspective- and rotation-tolerant zCode detector.
 *
 * WHY THIS IS NOT A SIMPLE "FIND THE CENTER" ROUTINE (history, because it
 * matters): the first version of this file assumed a frontal, upright
 * circle at an unknown center and scale. It passed its tests because those
 * tests only ever showed it a clean, upright code on a white background.
 * Against realistic views (tests/perspective_test.py) it decoded 0 of 18,
 * and reported "a code is here" on 8 of 12 scenes containing no code at
 * all — it simply locked onto whatever dark region looked best. This
 * rewrite handles viewing angle, rotation, off-center placement and
 * clutter, and refuses to report things that aren't zCodes.
 *
 * Stages: see detect.h. Geometry conventions: image pixels have x right,
 * y down, integer coordinates at pixel centers. The code plane follows the
 * SVG renderer: unit circle = the code's outer edge, y down, angles
 * clockwise on screen.
 */

#include "detect.h"
#include "polar_grid.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAU 6.283185307179586

#ifdef ZCODE_DETECT_DEBUG
#  define DBG(...) do { fprintf(stderr, "  [reject] " __VA_ARGS__); fprintf(stderr, "\n"); } while (0)
#else
#  define DBG(...) do { } while (0)
#endif

/* ===================================================================== */
/*  Small linear algebra                                                 */
/* ===================================================================== */

static void m3_mul(const double *A, const double *B, double *C) {
    double T[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            double s = 0;
            for (int k = 0; k < 3; k++) s += A[i * 3 + k] * B[k * 3 + j];
            T[i * 3 + j] = s;
        }
    memcpy(C, T, sizeof T);
}

/* Cyclic Jacobi eigen-decomposition of a symmetric n x n matrix (n small).
 * a is destroyed; w gets eigenvalues, v gets eigenvectors as COLUMNS. */
static void jacobi_eigen(double *a, int n, double *w, double *v) {
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) v[i * n + j] = (i == j) ? 1.0 : 0.0;
    for (int sweep = 0; sweep < 60; sweep++) {
        double off = 0;
        for (int i = 0; i < n; i++)
            for (int j = i + 1; j < n; j++) off += a[i * n + j] * a[i * n + j];
        if (off < 1e-26) break;
        for (int p = 0; p < n - 1; p++)
            for (int q = p + 1; q < n; q++) {
                double apq = a[p * n + q];
                if (fabs(apq) < 1e-300) continue;
                double theta = (a[q * n + q] - a[p * n + p]) / (2.0 * apq);
                double t = (theta >= 0 ? 1.0 : -1.0) / (fabs(theta) + sqrt(theta * theta + 1.0));
                double c = 1.0 / sqrt(t * t + 1.0), s = t * c;
                for (int k = 0; k < n; k++) {
                    double akp = a[k * n + p], akq = a[k * n + q];
                    a[k * n + p] = c * akp - s * akq;
                    a[k * n + q] = s * akp + c * akq;
                }
                for (int k = 0; k < n; k++) {
                    double apk = a[p * n + k], aqk = a[q * n + k];
                    a[p * n + k] = c * apk - s * aqk;
                    a[q * n + k] = s * apk + c * aqk;
                }
                for (int k = 0; k < n; k++) {
                    double vkp = v[k * n + p], vkq = v[k * n + q];
                    v[k * n + p] = c * vkp - s * vkq;
                    v[k * n + q] = s * vkp + c * vkq;
                }
            }
    }
    for (int i = 0; i < n; i++) w[i] = a[i * n + i];
}

/* ===================================================================== */
/*  Conics / ellipses                                                    */
/* ===================================================================== */
/* A conic is q = {a,b,c,d,e,f}:  a x^2 + b xy + c y^2 + d x + e y + f = 0 */

static int conic_fit(const double *x, const double *y, const unsigned char *use, int n, double q[6]) {
    double S[36];
    memset(S, 0, sizeof S);
    int cnt = 0;
    for (int i = 0; i < n; i++) {
        if (use && !use[i]) continue;
        double p[6] = { x[i] * x[i], x[i] * y[i], y[i] * y[i], x[i], y[i], 1.0 };
        for (int a = 0; a < 6; a++)
            for (int b = 0; b < 6; b++) S[a * 6 + b] += p[a] * p[b];
        cnt++;
    }
    if (cnt < 8) return 0;
    double w[6], V[36];
    jacobi_eigen(S, 6, w, V);
    int m = 0;
    for (int i = 1; i < 6; i++) if (w[i] < w[m]) m = i;
    for (int i = 0; i < 6; i++) q[i] = V[i * 6 + m];
    return 1;
}

/* First-order geometric distance of (x,y) from the conic. */
static double conic_dist(const double q[6], double x, double y) {
    double f = q[0] * x * x + q[1] * x * y + q[2] * y * y + q[3] * x + q[4] * y + q[5];
    double gx = 2 * q[0] * x + q[1] * y + q[3];
    double gy = q[1] * x + 2 * q[2] * y + q[4];
    double g = sqrt(gx * gx + gy * gy);
    return g > 1e-12 ? f / g : 1e9;
}

static int cmp_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* Fit with iterative outlier rejection (points beyond ~2.5x the median
 * residual are dropped and the fit repeated). floor_ keeps a nearly-perfect
 * fit from rejecting everything over rounding noise. */
static int conic_fit_robust(const double *x, const double *y, int n, double q[6], double floor_) {
    if (n < 12) return 0;
    unsigned char *use = (unsigned char *)malloc((size_t)n);
    double *res = (double *)malloc(sizeof(double) * (size_t)n);
    double *tmp = (double *)malloc(sizeof(double) * (size_t)n);
    if (!use || !res || !tmp) { free(use); free(res); free(tmp); return 0; }
    memset(use, 1, (size_t)n);
    int ok = 0;
    for (int it = 0; it < 5; it++) {
        if (!conic_fit(x, y, use, n, q)) { ok = 0; break; }
        for (int i = 0; i < n; i++) { res[i] = fabs(conic_dist(q, x[i], y[i])); tmp[i] = res[i]; }
        qsort(tmp, (size_t)n, sizeof(double), cmp_double);
        double thr = 2.5 * tmp[n / 2];
        if (thr < floor_) thr = floor_;
        int cnt = 0;
        for (int i = 0; i < n; i++) { use[i] = res[i] <= thr; cnt += use[i]; }
        if (cnt < 12) { ok = 0; break; }
        ok = 1;
    }
    if (ok) ok = conic_fit(x, y, use, n, q);
    free(use); free(res); free(tmp);
    return ok;
}

typedef struct { double cx, cy, a, b, th; } ellipse_t; /* a >= b; th = major-axis angle */

static int conic_to_ellipse(const double q[6], ellipse_t *e) {
    double a = q[0], b = q[1], c = q[2], d = q[3], ee = q[4], f = q[5];
    double det = 4 * a * c - b * b;
    if (!(det > 0)) return 0; /* not an ellipse */
    double cx = (b * ee - 2 * c * d) / det;
    double cy = (b * d - 2 * a * ee) / det;
    double fc = f + 0.5 * (d * cx + ee * cy);
    double mean = 0.5 * (a + c);
    double R = sqrt(0.25 * (a - c) * (a - c) + 0.25 * b * b);
    double mu1 = mean + R, mu2 = mean - R; /* mu1 >= mu2 */
    if (!(-fc / mu1 > 0) || !(-fc / mu2 > 0)) return 0;
    e->cx = cx; e->cy = cy;
    /* A conic's overall sign is arbitrary (it comes out of an eigenvector),
     * so which eigenvalue belongs to the longer axis is NOT fixed — it
     * depends on that sign. An earlier version assumed it was, and so
     * sometimes labelled the SHORT semi-axis "a". Geometry stayed
     * self-consistent, but any code comparing a/b between two separately
     * fitted ellipses saw nonsense and rejected valid perspective fits.
     * Order by actual magnitude instead. psi is the direction of mu1's
     * eigenvector. */
    double s1 = sqrt(-fc / mu1), s2 = sqrt(-fc / mu2);
    double psi = 0.5 * atan2(b, a - c);
    if (s1 >= s2) { e->a = s1; e->b = s2; e->th = psi; }
    else          { e->a = s2; e->b = s1; e->th = psi + 0.5 * TAU / 2.0; }
    return 1;
}

static void ellipse_affine(const ellipse_t *e, double A[4]) {
    double c = cos(e->th), s = sin(e->th);
    A[0] = e->a * c; A[1] = -e->b * s;
    A[2] = e->a * s; A[3] = e->b * c;
}

/* ===================================================================== */
/*  Image access                                                          */
/* ===================================================================== */

static double samp(const uint8_t *px, int w, int h, double x, double y) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > w - 1.001) x = w - 1.001;
    if (y > h - 1.001) y = h - 1.001;
    int ix = (int)x, iy = (int)y;
    double fx = x - ix, fy = y - iy;
    const uint8_t *p = px + (size_t)iy * (size_t)w + (size_t)ix;
    double a = p[0] * (1 - fx) + p[1] * fx;
    double b = p[w] * (1 - fx) + p[w + 1] * fx;
    return a * (1 - fy) + b * fy;
}

static int inside(int w, int h, double x, double y) { return x >= 0 && y >= 0 && x <= w - 1.0 && y <= h - 1.0; }

static int apply_h(const double H[9], double x, double y, double *ox, double *oy) {
    double X = H[0] * x + H[1] * y + H[2];
    double Y = H[3] * x + H[4] * y + H[5];
    double Z = H[6] * x + H[7] * y + H[8];
    if (fabs(Z) < 1e-12) return 0;
    *ox = X / Z; *oy = Y / Z;
    return 1;
}

/* ===================================================================== */
/*  Stage 1: seeds — solid dark discs                                    */
/* ===================================================================== */

/* "Dark" is judged RELATIVE to the local mean, over a window large enough
 * to hold a whole bullseye plus margin. That is deliberate: a global
 * threshold calls every shadow, dark sweater and black bezel "dark", and a
 * window smaller than a large disc would hollow it out. Relative to a big
 * window, only things darker than their surroundings count, and the
 * interior of a large uniformly-dark region (which equals its own mean)
 * does not. */
static unsigned char *make_dark_mask(const uint8_t *px, int w, int h) {
    size_t iw = (size_t)w + 1;
    uint32_t *I = (uint32_t *)calloc(iw * ((size_t)h + 1), sizeof(uint32_t));
    unsigned char *mask = (unsigned char *)calloc((size_t)w * (size_t)h, 1);
    if (!I || !mask) { free(I); free(mask); return NULL; }
    for (int y = 0; y < h; y++) {
        uint32_t row = 0;
        for (int x = 0; x < w; x++) {
            row += px[(size_t)y * w + x];
            I[(size_t)(y + 1) * iw + (x + 1)] = I[(size_t)y * iw + (x + 1)] + row;
        }
    }
    int win = (w < h ? w : h) / 3;
    if (win < 15) win = 15;
    if (!(win & 1)) win++;
    int hw = win / 2;
    for (int y = 0; y < h; y++) {
        int y0 = y - hw < 0 ? 0 : y - hw, y1 = y + hw >= h ? h - 1 : y + hw;
        for (int x = 0; x < w; x++) {
            int x0 = x - hw < 0 ? 0 : x - hw, x1 = x + hw >= w ? w - 1 : x + hw;
            uint32_t sum = I[(size_t)(y1 + 1) * iw + (x1 + 1)] - I[(size_t)y0 * iw + (x1 + 1)]
                         - I[(size_t)(y1 + 1) * iw + x0] + I[(size_t)y0 * iw + x0];
            double area = (double)(x1 - x0 + 1) * (double)(y1 - y0 + 1);
            double mean = sum / area;
            double v = px[(size_t)y * w + x];
            mask[(size_t)y * w + x] = (mean >= 40.0 && v < 0.78 * mean) ? 1 : 0;
        }
    }
    free(I);
    return mask;
}

/* 3-4 chamfer distance transform: value/3 ~ Euclidean distance (within a
 * few percent), which is plenty for seeding. Outside the image counts as
 * background. */
static uint16_t *dist_transform(const unsigned char *mask, int w, int h) {
    uint16_t *d = (uint16_t *)malloc((size_t)w * (size_t)h * sizeof(uint16_t));
    if (!d) return NULL;
    for (size_t i = 0; i < (size_t)w * h; i++) d[i] = mask[i] ? 60000 : 0;
#define D(xx, yy) (((xx) < 0 || (xx) >= w || (yy) < 0 || (yy) >= h) ? 0 : d[(size_t)(yy) * w + (xx)])
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * w + x;
            if (!d[i]) continue;
            unsigned v = d[i], t;
            t = D(x - 1, y) + 3u;     if (t < v) v = t;
            t = D(x - 1, y - 1) + 4u; if (t < v) v = t;
            t = D(x, y - 1) + 3u;     if (t < v) v = t;
            t = D(x + 1, y - 1) + 4u; if (t < v) v = t;
            d[i] = (uint16_t)v;
        }
    for (int y = h - 1; y >= 0; y--)
        for (int x = w - 1; x >= 0; x--) {
            size_t i = (size_t)y * w + x;
            if (!d[i]) continue;
            unsigned v = d[i], t;
            t = D(x + 1, y) + 3u;     if (t < v) v = t;
            t = D(x + 1, y + 1) + 4u; if (t < v) v = t;
            t = D(x, y + 1) + 3u;     if (t < v) v = t;
            t = D(x - 1, y + 1) + 4u; if (t < v) v = t;
            d[i] = (uint16_t)v;
        }
#undef D
    return d;
}

typedef struct { int x, y; double r; } seed_t;

#define MAX_SEEDS 128
#define MIN_DISC_R 5.0 /* px; a disc this small means a code ~60px across — below what decodes anyway */

static int find_seeds(const uint16_t *d, int w, int h, seed_t *seeds) {
    size_t N = (size_t)w * h;
    int dmin3 = (int)(MIN_DISC_R * 3);
    int maxd = 0;
    size_t cnt = 0;
    for (size_t i = 0; i < N; i++) {
        if (d[i] >= dmin3) { cnt++; if (d[i] > maxd) maxd = d[i]; }
    }
    if (cnt == 0) return 0;
    size_t *start = (size_t *)calloc((size_t)maxd + 2, sizeof(size_t));
    uint32_t *order = (uint32_t *)malloc(cnt * sizeof(uint32_t));
    unsigned char *sup = (unsigned char *)calloc(N, 1);
    if (!start || !order || !sup) { free(start); free(order); free(sup); return 0; }
    for (size_t i = 0; i < N; i++) if (d[i] >= dmin3) start[d[i]]++;
    /* descending: bucket for the largest distance first */
    size_t pos = 0;
    for (int v = maxd; v >= dmin3; v--) { size_t c = start[v]; start[v] = pos; pos += c; }
    for (size_t i = 0; i < N; i++) if (d[i] >= dmin3) order[start[d[i]]++] = (uint32_t)i;

    int n = 0;
    double rmax = (w < h ? w : h) / 3.0;
    for (size_t k = 0; k < cnt && n < MAX_SEEDS; k++) {
        size_t idx = order[k];
        if (sup[idx]) continue;
        int x = (int)(idx % (size_t)w), y = (int)(idx / (size_t)w);
        double r = d[idx] / 3.0;
        int rr = (int)(r * 1.6) + 1;
        if (r <= rmax) { seeds[n].x = x; seeds[n].y = y; seeds[n].r = r; n++; }
        for (int yy = y - rr; yy <= y + rr; yy++) {
            if (yy < 0 || yy >= h) continue;
            for (int xx = x - rr; xx <= x + rr; xx++) {
                if (xx < 0 || xx >= w) continue;
                sup[(size_t)yy * w + xx] = 1;
            }
        }
    }
    free(start); free(order); free(sup);
    return n;
}

/* ===================================================================== */
/*  Stage 2/3: verify a seed is a zCode, and recover its geometry         */
/* ===================================================================== */

static double percentile90_box(const uint8_t *px, int w, int h, double cx, double cy, double half) {
    enum { G = 20 };
    double v[G * G];
    for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++)
            v[j * G + i] = samp(px, w, h, cx + (i / (G - 1.0) * 2 - 1) * half, cy + (j / (G - 1.0) * 2 - 1) * half);
    qsort(v, G * G, sizeof(double), cmp_double);
    return v[(int)(0.9 * (G * G - 1))];
}

/* Sample at normalized ellipse coordinates: rho is in units of the disc
 * ellipse (rho = 1 is the disc's edge). */
static double samp_aff(const uint8_t *px, int w, int h, const ellipse_t *e, const double A[4], double rho, double phi) {
    double u = rho * cos(phi), v = rho * sin(phi);
    return samp(px, w, h, e->cx + A[0] * u + A[1] * v, e->cy + A[2] * u + A[3] * v);
}

static void outline_ellipse(const double H[9], detect_candidate *out) {
    enum { N = 72 };
    double x[N], y[N];
    int n = 0;
    for (int k = 0; k < N; k++) {
        double a = TAU * k / N, px, py;
        if (apply_h(H, POLAR_OUTER_R * cos(a), POLAR_OUTER_R * sin(a), &px, &py)) { x[n] = px; y[n] = py; n++; }
    }
    out->cx = out->cy = out->axis_a = out->axis_b = out->angle = 0;
    if (n < 24) return;
    double mx = 0, my = 0;
    for (int i = 0; i < n; i++) { mx += x[i]; my += y[i]; }
    mx /= n; my /= n;
    double s = 0;
    for (int i = 0; i < n; i++) s += hypot(x[i] - mx, y[i] - my);
    s /= n;
    if (s < 1e-9) return;
    for (int i = 0; i < n; i++) { x[i] = (x[i] - mx) / s; y[i] = (y[i] - my) / s; }
    double q[6];
    ellipse_t e;
    if (!conic_fit(x, y, NULL, n, q) || !conic_to_ellipse(q, &e)) return;
    out->cx = (float)(mx + s * e.cx);
    out->cy = (float)(my + s * e.cy);
    out->axis_a = (float)(s * e.a);
    out->axis_b = (float)(s * e.b);
    out->angle = (float)e.th;
}


/* ===================================================================== */
/*  Perspective: search for the tilt that lines up the code's outer edge  */
/* ===================================================================== */
/* The disc's edge is fitted accurately (E1) and pins down most of the
 * plane-to-image homography. What it cannot give is the tilt — and tilt is
 * exactly what moves the OUTER rings, which is where the data lives.
 *
 * The homographies that map the disc's circle onto E1 exactly form a
 * 3-parameter family: in-plane rotation (irrelevant here) and a 2-parameter
 * "tilt" (a Lorentz boost of the circle, in the hyperbolic-disc picture:
 * direction alpha, strength eta). So: search (alpha, eta) — plus a small
 * scale/offset correction to absorb E1's own fitting error, which gets
 * magnified ~5x out at the rim — for the one under which the code's outer
 * edge has "dark just inside, light just outside".
 *
 * Why not detect the outer ellipse directly (the first approach here, kept
 * in git history as detect_concentric)? It followed the outermost dark
 * pixel along rays, which chains straight from the code's rim into any dark
 * background starting at the card edge. This objective only ever probes
 * radii ~0.93-0.99 of the code, so a dark background beyond the card
 * cannot contaminate it. The outermost data ring is always the Reed-Solomon
 * parity (see below), so about half of its modules are dark whatever the
 * payload is.
 *
 * NOTE on code density: payloads are zero-padded, so the INNER and MIDDLE
 * rings of a code are mostly white; only the parity band at the rim is
 * reliably ~50% dark. Any check assuming "data is ~50% dark everywhere"
 * wrongly rejects real codes (an earlier version of this file did). */

static void persp_build(const double Haff[9], double r1, const double p[5], double H[9]) {
    /* p = { alpha, eta, scale, dx, dy } */
    double ch = cosh(p[1]), sh = sinh(p[1]), nx = cos(p[0]), ny = sin(p[0]);
    double B[9] = {
        1 + (ch - 1) * nx * nx, (ch - 1) * nx * ny,     sh * nx,
        (ch - 1) * nx * ny,     1 + (ch - 1) * ny * ny, sh * ny,
        sh * nx,                sh * ny,                ch
    };
    double S[9] = { p[2] / r1, 0, 0, 0, p[2] / r1, 0, 0, 0, 1 };
    double T[9] = { 1, 0, p[3], 0, 1, p[4], 0, 0, 1 };
    double t1[9], t2[9];
    m3_mul(Haff, B, t1);
    m3_mul(t1, S, t2);
    m3_mul(T, t2, H);
}

/* Mean of (outside - inside) brightness across the rim, normalised by the
 * paper/ink contrast. Positive and large when the probes straddle a
 * dark-to-light edge all the way round. */
#define EDGE_NA 180

/* cos/sin for the EDGE_NA probe angles, computed once per search rather
 * than on each of the ~1,000 objective evaluations. */
typedef struct { double c[EDGE_NA], s[EDGE_NA]; } trig_table;
static void trig_init(trig_table *t) {
    for (int k = 0; k < EDGE_NA; k++) { t->c[k] = cos(TAU * k / EDGE_NA); t->s[k] = sin(TAU * k / EDGE_NA); }
}

static double edge_objective(const uint8_t *px, int w, int h, const double H[9],
                             double r_in, double r_out, double contrast, const trig_table *tt) {
    enum { NA = EDGE_NA };
    double acc = 0;
    int cnt = 0;
    for (int k = 0; k < NA; k++) {
        double c = tt->c[k], sn = tt->s[k], xi, yi, xo, yo;
        if (!apply_h(H, r_in * c, r_in * sn, &xi, &yi) || !apply_h(H, r_out * c, r_out * sn, &xo, &yo)) continue;
        if (!inside(w, h, xi, yi) || !inside(w, h, xo, yo)) continue;
        acc += samp(px, w, h, xo, yo) - samp(px, w, h, xi, yi);
        cnt++;
    }
    if (cnt < NA * 6 / 10) return -1e9; /* mostly out of frame */
    return acc / (cnt * contrast);
}

/* Rim edge + disc edge. The disc edge matters: the scale/offset parameters
 * exist to absorb E1's small fitting error, but with only the rim scored the
 * optimiser can trade a few pixels of centre offset for a better rim match,
 * leaving the INTERIOR rings off. The disc is the most dependable feature in
 * the code (a full circle, always present, high contrast), so scoring it too
 * pins the model down at both ends. */
static double total_objective(const uint8_t *px, int w, int h, const double H[9], int sharp,
                              double contrast, double *rim_out_score, const trig_table *tt) {
    double rim = edge_objective(px, w, h, H, sharp ? 0.94 : 0.93, sharp ? 0.96 : 0.99, contrast, tt);
    double disc = edge_objective(px, w, h, H, sharp ? 0.172 : 0.165, sharp ? 0.188 : 0.205, contrast, tt);
    if (rim_out_score) *rim_out_score = rim;
    if (rim < -1e8 || disc < -1e8) return -1e9;
    return rim + disc;
}

/* Returns the rim edge score (of the final model) and fills H. */
static double refine_perspective(const uint8_t *px, int w, int h, const double Haff[9], double r1,
                                 double contrast, double H[9]) {
    double best[5] = { 0, 0, 1, 0, 0 }, bs = -1e18, Ht[9];
    trig_table tt;
    trig_init(&tt);

    /* Stage A, coarse: every tilt direction x strength, wide probes. eta ~
     * (R/d) sin(tilt) * r1 — a few hundredths at most for realistic handheld
     * distances. (The stages after this one do the real work; this only has
     * to land in their basin of attraction.) */
    for (int ai = 0; ai < 24; ai++)
        for (int ei = 0; ei <= 24; ei++) {
            if (ei == 0 && ai > 0) continue;
            double p[5] = { TAU * ai / 24, ei * 0.005, 1, 0, 0 };
            persp_build(Haff, r1, p, Ht);
            double sc = total_objective(px, w, h, Ht, 0, contrast, NULL, &tt);
            if (sc > bs) { bs = sc; memcpy(best, p, sizeof best); }
        }

    /* Stages B and C: coordinate descent on all five parameters, first with
     * WIDE probes, then SHARP ones. The sharp objective is zero everywhere
     * the rim is more than ~1.5px off (a plateau with no gradient), so
     * starting it cold can stall; the wide one is smooth over +-3px and
     * centres the model first. */
    static const double init_steps[5] = { 0.10, 0.004, 0.01, 1.5, 1.5 };
    static const double sharp_steps[5] = { 0.02, 0.001, 0.003, 0.5, 0.5 };
    double steps[5], cur = 0, rim = 0;
    for (int phase = 0; phase < 2; phase++) {
        const int rounds = phase == 0 ? 5 : 6;
        for (int d = 0; d < 5; d++) steps[d] = phase == 0 ? init_steps[d] : sharp_steps[d];
        persp_build(Haff, r1, best, Ht);
        cur = total_objective(px, w, h, Ht, phase, contrast, &rim, &tt);
        for (int round = 0; round < rounds; round++) {
            for (int iter = 0; iter < 5; iter++) {
                int improved = 0;
                for (int d = 0; d < 5; d++)
                    for (int sgn = -1; sgn <= 1; sgn += 2) {
                        double q[5], r2;
                        memcpy(q, best, sizeof q);
                        q[d] += sgn * steps[d];
                        if (q[1] < 0) { q[1] = -q[1]; q[0] += TAU / 2; } /* a negative boost is the opposite direction */
                        persp_build(Haff, r1, q, Ht);
                        double sc = total_objective(px, w, h, Ht, phase, contrast, &r2, &tt);
                        if (sc > cur) { cur = sc; rim = r2; memcpy(best, q, sizeof best); improved = 1; }
                    }
                if (!improved) break;
            }
            for (int d = 0; d < 5; d++) steps[d] *= 0.5;
        }
    }
    persp_build(Haff, r1, best, H);
    return rim;
}

static int analyze_seed(const uint8_t *px, int w, int h, const seed_t *sd, detect_candidate *out) {
    const double R0 = sd->r, sx = sd->x, sy = sd->y;

    /* Intensity levels: the disc interior, and "paper". */
    double dark = samp(px, w, h, sx, sy);
    for (int k = 0; k < 8; k++) dark += samp(px, w, h, sx + 0.5 * R0 * cos(TAU * k / 8), sy + 0.5 * R0 * sin(TAU * k / 8));
    dark /= 9.0;
    double paper = percentile90_box(px, w, h, sx, sy, 8.0 * R0);
    if (paper - dark < 45.0) { DBG("contrast %.0f<45", paper - dark); return 0; } /* not enough contrast to be a printed/displayed code */
    double thr = 0.5 * (dark + paper);

    /* Trace the disc's edge outward from the seed along rays. */
    enum { NT = 72 };
    double bx[NT], by[NT];
    int nb = 0;
    double step = R0 / 50.0 > 0.25 ? R0 / 50.0 : 0.25;
    for (int k = 0; k < NT; k++) {
        double a = TAU * k / NT, dx = cos(a), dy = sin(a);
        double vprev = samp(px, w, h, sx, sy), tprev = 0;
        for (double t = step; t <= 4.5 * R0; t += step) {
            double v = samp(px, w, h, sx + t * dx, sy + t * dy);
            if (v > thr) {
                double tc = tprev + step * (thr - vprev) / (v - vprev);
                bx[nb] = sx + tc * dx; by[nb] = sy + tc * dy; nb++;
                break;
            }
            vprev = v; tprev = t;
        }
    }
    if (nb < 40) { DBG("edge trace found only %d points", nb); return 0; }

    double mx = 0, my = 0;
    for (int i = 0; i < nb; i++) { mx += bx[i]; my += by[i]; }
    mx /= nb; my /= nb;
    double s = 0;
    for (int i = 0; i < nb; i++) s += hypot(bx[i] - mx, by[i] - my);
    s /= nb;
    if (s < 2.5) { DBG("disc too small s=%.1f", s); return 0; }
    double nx[NT], ny[NT];
    for (int i = 0; i < nb; i++) { nx[i] = (bx[i] - mx) / s; ny[i] = (by[i] - my) / s; }

    double q1[6];
    if (!conic_fit_robust(nx, ny, nb, q1, 0.02)) { DBG("E1 conic fit failed"); return 0; }
    ellipse_t e1n;
    if (!conic_to_ellipse(q1, &e1n)) { DBG("E1 not an ellipse"); return 0; }
    ellipse_t e1 = { mx + s * e1n.cx, my + s * e1n.cy, s * e1n.a, s * e1n.b, e1n.th };
    if (e1.b < 3.0 || e1.a / e1.b > 5.5 || e1.b < 0.6 * R0 || e1.a > 3.2 * R0) { DBG("E1 implausible a=%.1f b=%.1f R0=%.1f", e1.a, e1.b, R0); return 0; }
    double A1[4];
    ellipse_affine(&e1, A1);

    /* ---- Structure check: is this actually a zCode? ---- */
    int bad = 0;
    for (int k = 0; k < 24; k++)
        if (samp_aff(px, w, h, &e1, A1, 0.55, TAU * k / 24) > thr) bad++;
    if (bad > 2) { DBG("interior not dark (%d bad)", bad); return 0; }

    int light = 0;
    for (int k = 0; k < 48; k++)
        if (samp_aff(px, w, h, &e1, A1, 1.11, TAU * k / 48) > thr) light++;
    if (light < 34) { DBG("gap not light (%d/48)", light); return 0; }

    enum { NS = 256 };
    double ring[NS];
    int darkn = 0;
    for (int k = 0; k < NS; k++) {
        ring[k] = samp_aff(px, w, h, &e1, A1, 1.33, TAU * k / NS);
        if (ring[k] < thr) darkn++;
    }
    double margin = 0.12 * (paper - dark);
    int state = ring[0] < thr ? 1 : 0, trans = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < NS; k++) {
            double v = ring[k];
            int ns = state;
            if (state == 0 && v < thr - margin) ns = 1;
            else if (state == 1 && v > thr + margin) ns = 0;
            if (ns != state) { state = ns; if (pass == 1) trans++; }
        }
    double dfrac = darkn / (double)NS;
    /* The timing ring has 64 alternating wedges: 128 edges around... no —
     * 32 dark wedges, each with a leading and trailing edge = 64 transitions. */
    if (trans < 34 || trans > 96 || dfrac < 0.30 || dfrac > 0.70) { DBG("timing ring: %d transitions, dark frac %.2f", trans, dfrac); return 0; }

    unsigned lcg = 2463534242u;
    int ddark = 0, dn = 160;
    for (int k = 0; k < dn; k++) {
        lcg = lcg * 1664525u + 1013904223u; double ra = ((lcg >> 8) & 0xFFFF) / 65536.0;
        lcg = lcg * 1664525u + 1013904223u; double rb = ((lcg >> 8) & 0xFFFF) / 65536.0;
        if (samp_aff(px, w, h, &e1, A1, 2.0 + 2.8 * ra, TAU * rb) < thr) ddark++;
    }
    double datafrac = ddark / (double)dn;
    /* Only reject "no ink at all" / "all ink". Real codes are often mostly
     * white inside (zero-padded payload), so a 50%-dark expectation is wrong. */
    if (datafrac < 0.02 || datafrac > 0.90) { DBG("data dark fraction %.2f", datafrac); return 0; }

    double score = (1.0 - fabs(trans - 64.0) / 64.0) + (1.0 - fabs(dfrac - 0.5) * 2.0)
                 + light / 48.0;

    /* ---- Perspective: line up the outer edge ---- */
    const double r1 = POLAR_BULLSEYE_RING_R;
    double Haff[9] = { A1[0], A1[1], e1.cx, A1[2], A1[3], e1.cy, 0, 0, 1 };
    double H[9];
    double edge = refine_perspective(px, w, h, Haff, r1, paper - dark, H);
#ifdef ZCODE_DETECT_DEBUG
    fprintf(stderr, "  [seed %.0f,%.0f] outer-edge score %.3f\n", sx, sy, edge);
#endif
    if (edge < 0.12) { DBG("outer edge not found (score %.3f)", edge); return 0; }
    score += 2.0 * edge;

    memcpy(out->H, H, sizeof H);
    out->score = score;
    outline_ellipse(H, out);
    return out->axis_b > 1.0f;
}

static int cmp_cand(const void *a, const void *b) {
    double x = ((const detect_candidate *)a)->score, y = ((const detect_candidate *)b)->score;
    return (x < y) - (x > y); /* descending */
}

int detect_find_candidates(const uint8_t *pixels, int width, int height, detect_candidate *out, int max_out) {
    if (!pixels || width < 32 || height < 32 || max_out <= 0) return 0;
    unsigned char *mask = make_dark_mask(pixels, width, height);
    if (!mask) return 0;
    uint16_t *dist = dist_transform(mask, width, height);
    free(mask);
    if (!dist) return 0;
    seed_t seeds[MAX_SEEDS];
    int ns = find_seeds(dist, width, height, seeds);
    free(dist);

    detect_candidate found[MAX_SEEDS];
    int nf = 0;
    for (int i = 0; i < ns; i++)
        if (analyze_seed(pixels, width, height, &seeds[i], &found[nf])) nf++;
    if (nf == 0) return 0;
    qsort(found, (size_t)nf, sizeof(found[0]), cmp_cand);

    /* Several seeds can land on one code (a tilted disc's ridge is long):
     * keep only the best of any cluster. */
    int n = 0;
    for (int i = 0; i < nf && n < max_out; i++) {
        int dup = 0;
        for (int j = 0; j < n; j++) {
            double dd = hypot(found[i].cx - out[j].cx, found[i].cy - out[j].cy);
            double minb = out[j].axis_b < found[i].axis_b ? out[j].axis_b : found[i].axis_b;
            if (dd < 0.6 * minb) { dup = 1; break; }
        }
        if (!dup) out[n++] = found[i];
    }
    return n;
}

/* ===================================================================== */
/*  Stage 4: sampling the module grid                                    */
/* ===================================================================== */

static double plane_sample(const uint8_t *px, int w, int h, const double H[9], double x, double y) {
    double ix, iy;
    if (!apply_h(H, x, y, &ix, &iy) || !inside(w, h, ix, iy)) return 255.0; /* off-frame reads as white */
    return samp(px, w, h, ix, iy);
}

/* Rotation phase from the timing ring: the 64 alternating wedges are a
 * periodic signal with period 2 sectors, so correlating against a square
 * wave pins the phase to within a fraction of a sector. */
static double timing_phase(const uint8_t *px, int w, int h, const double H[9], int mirror) {
    enum { NA = 256, NP = 64 };
    const double delta = TAU / POLAR_SECTORS;
    double v[NA], mean = 0;
    for (int k = 0; k < NA; k++) {
        double th = TAU * k / NA, acc = 0;
        for (int j = -1; j <= 1; j++) {
            double r = 0.5 * (POLAR_TIMING_INNER_R + POLAR_TIMING_OUTER_R) + j * 0.008;
            acc += plane_sample(px, w, h, H, r * cos(th), r * sin(th));
        }
        v[k] = acc / 3.0;
        mean += v[k];
    }
    mean /= NA;
    double best = -1e300, bestd = 0;
    for (int p = 0; p < NP; p++) {
        double dl = 2.0 * delta * p / NP, sc = 0;
        for (int k = 0; k < NA; k++) {
            double th = TAU * k / NA;
            double u = mirror ? (dl - th) / delta : (th - dl) / delta;
            long j = (long)floor(u);
            int black = (((j % 2) + 2) % 2) == 0; /* even sector index = black */
            sc += (black ? 1.0 : -1.0) * (mean - v[k]);
        }
        if (sc > best) { best = sc; bestd = dl; }
    }
    return bestd;
}

int detect_sample_modules(const uint8_t *px, int w, int h, const detect_candidate *c, int mirror, uint8_t *out_bits) {
    if (!px || !c || !out_bits) return 0;
    const double delta = TAU / POLAR_SECTORS;
    const double phase = timing_phase(px, w, h, c->H, mirror);
    const double thick = (POLAR_DATA_OUTER_R - POLAR_DATA_INNER_R) / POLAR_RINGS;

    double bright[POLAR_RINGS * POLAR_SECTORS]; /* on the stack, not static: callers may run concurrently */
    int hist[256];
    memset(hist, 0, sizeof hist);
    for (int ring = 0; ring < POLAR_RINGS; ring++) {
        double r = POLAR_DATA_INNER_R + (ring + 0.5) * thick;
        for (int sec = 0; sec < POLAR_SECTORS; sec++) {
            double phi = mirror ? phase - (sec + 0.5) * delta : phase + (sec + 0.5) * delta;
            double cr = cos(phi), sr = sin(phi);
            /* Centre plus four neighbours, offset in code-plane units so the
             * patch follows the perspective-warped module shape. */
            double dr = 0.28 * thick, dt = 0.28 * r * delta;
            double acc = 0;
            const double off[5][2] = { { 0, 0 }, { dr, 0 }, { -dr, 0 }, { 0, dt }, { 0, -dt } };
            for (int k = 0; k < 5; k++) {
                double rr = r + off[k][0];
                double x = rr * cr - off[k][1] * sr, y = rr * sr + off[k][1] * cr;
                acc += plane_sample(px, w, h, c->H, x, y);
            }
            double b = acc / 5.0;
            bright[ring * POLAR_SECTORS + sec] = b;
            int bi = (int)(b + 0.5);
            hist[bi < 0 ? 0 : (bi > 255 ? 255 : bi)]++;
        }
    }
    /* Otsu threshold over the sampled module brightnesses: robust to overall
     * exposure and to the paper/screen being any shade of white. */
    const int total = POLAR_RINGS * POLAR_SECTORS;
    double sum = 0;
    for (int i = 0; i < 256; i++) sum += i * (double)hist[i];
    double sumB = 0, wB = 0, maxv = -1;
    int thr = 128;
    for (int t = 0; t < 256; t++) {
        wB += hist[t];
        if (wB == 0) continue;
        double wF = total - wB;
        if (wF == 0) break;
        sumB += t * (double)hist[t];
        double mB = sumB / wB, mF = (sum - sumB) / wF;
        double between = wB * wF * (mB - mF) * (mB - mF);
        if (between > maxv) { maxv = between; thr = t; }
    }
    for (int i = 0; i < total; i++) out_bits[i] = bright[i] <= thr ? 1 : 0;
    return 1;
}
