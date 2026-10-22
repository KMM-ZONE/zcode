#include "rs_ecc.h"
#include <string.h>
#include <stdlib.h>

/* ---- GF(256) arithmetic, primitive polynomial 0x11d ---------------- */

static uint8_t gf_exp[512];
static uint8_t gf_log[256];
static int gf_ready = 0;

static void gf_init(void) {
    if (gf_ready) return;
    int x = 1;
    for (int i = 0; i < 255; i++) {
        gf_exp[i] = (uint8_t)x;
        gf_log[x] = (uint8_t)i;
        x <<= 1;
        if (x & 0x100) x ^= 0x11d;
    }
    for (int i = 255; i < 512; i++) gf_exp[i] = gf_exp[i - 255];
    gf_ready = 1;
}

static uint8_t gf_mul(uint8_t a, uint8_t b) {
    if (a == 0 || b == 0) return 0;
    return gf_exp[gf_log[a] + gf_log[b]];
}

static uint8_t gf_div(uint8_t a, uint8_t b) {
    /* caller guarantees b != 0 */
    if (a == 0) return 0;
    int diff = (int)gf_log[a] - (int)gf_log[b];
    if (diff < 0) diff += 255;
    return gf_exp[diff];
}

static uint8_t gf_pow(uint8_t a, int power) {
    if (a == 0) return (power == 0) ? 1 : 0;
    int e = ((int)gf_log[a] * power) % 255;
    if (e < 0) e += 255;
    return gf_exp[e];
}

/* ---- Generator polynomial ------------------------------------------- */

/* g has room for nsym+1 coefficients, g[0] is the highest-degree term's
 * coefficient is NOT how this is laid out — see comment in rs_encode for
 * the convention actually used (g[0]=1 constant term growing upward, kept
 * consistent with the LFSR encode loop below). */
static void rs_generator_poly(int nsym, uint8_t *g) {
    memset(g, 0, nsym + 1);
    g[0] = 1;
    size_t len = 1;
    for (int i = 0; i < nsym; i++) {
        uint8_t root = gf_exp[i % 255];
        uint8_t new_g[256];
        memset(new_g, 0, len + 1);
        for (size_t j = 0; j < len; j++) {
            new_g[j + 1] ^= g[j];
            new_g[j]     ^= gf_mul(g[j], root);
        }
        memcpy(g, new_g, len + 1);
        len++;
    }
}

/* ---- Encode (systematic, LFSR division) ------------------------------ */

void rs_encode(const uint8_t *data, size_t data_len, size_t parity_len, uint8_t *out) {
    gf_init();
    memcpy(out, data, data_len);

    uint8_t gen[256];
    rs_generator_poly((int)parity_len, gen);
    /* rs_generator_poly builds ascending-power order (gen[0] = constant
     * term, gen[parity_len] = leading/monic term) — verified directly
     * against its roots in tests/gen_poly_test.c. The LFSR loop below
     * needs descending order (gen[0] = leading term), the conventional
     * layout for this shift-register algorithm. Reverse in place. This
     * mismatch was the actual bug behind the first failing test run —
     * see README.md's "Verification" section. */
    for (size_t i = 0; i < (parity_len + 1) / 2; i++) {
        uint8_t tmp = gen[i];
        gen[i] = gen[parity_len - i];
        gen[parity_len - i] = tmp;
    }

    uint8_t *remainder = (uint8_t *)calloc(parity_len, 1);
    for (size_t i = 0; i < data_len; i++) {
        uint8_t coef = data[i] ^ remainder[0];
        for (size_t j = 0; j + 1 < parity_len; j++) {
            remainder[j] = remainder[j + 1] ^ gf_mul(gen[j + 1], coef);
        }
        remainder[parity_len - 1] = gf_mul(gen[parity_len], coef);
    }
    memcpy(out + data_len, remainder, parity_len);
    free(remainder);
}

/* ---- Decode: syndromes, Berlekamp-Massey, Chien, Forney --------------- */

/* Evaluates codeword (as a polynomial, codeword[0] = highest-degree
 * coefficient, matching the encode convention — the codeword is read as
 * data||parity, most-significant byte first) at x = gf_exp[power]. */
static uint8_t poly_eval_codeword(const uint8_t *codeword, size_t n, int power) {
    uint8_t x = gf_exp[power % 255];
    uint8_t result = 0;
    for (size_t i = 0; i < n; i++) {
        result = gf_mul(result, x) ^ codeword[i];
    }
    return result;
}

int rs_decode(uint8_t *codeword, size_t data_len, size_t parity_len) {
    gf_init();
    size_t n = data_len + parity_len;

    /* 1. Syndromes. All-zero => no errors. */
    uint8_t syn[256];
    int has_error = 0;
    for (size_t i = 0; i < parity_len; i++) {
        syn[i] = poly_eval_codeword(codeword, n, (int)i);
        if (syn[i] != 0) has_error = 1;
    }
    if (!has_error) return 0;

    /* 2. Berlekamp-Massey: find the error locator polynomial. */
    uint8_t C[256], B[256]; /* current / previous locator candidates */
    memset(C, 0, sizeof(C)); memset(B, 0, sizeof(B));
    C[0] = 1; B[0] = 1;
    size_t L = 0; /* current locator degree */
    int m = 1;
    uint8_t b = 1;

    for (size_t nIter = 0; nIter < parity_len; nIter++) {
        /* discrepancy */
        uint8_t delta = syn[nIter];
        for (size_t i = 1; i <= L; i++) {
            delta ^= gf_mul(C[i], syn[nIter - i]);
        }
        if (delta == 0) {
            m++;
        } else if (2 * L <= nIter) {
            uint8_t T[256];
            memcpy(T, C, sizeof(T));
            uint8_t coef = gf_div(delta, b);
            for (int i = 0; i + m <= 255; i++) {
                if ((size_t)i > parity_len) break;
                C[i + m] ^= gf_mul(coef, B[i]);
            }
            L = nIter + 1 - L;
            memcpy(B, T, sizeof(B));
            b = delta;
            m = 1;
        } else {
            uint8_t coef = gf_div(delta, b);
            for (int i = 0; i + m <= 255; i++) {
                if ((size_t)i > parity_len) break;
                C[i + m] ^= gf_mul(coef, B[i]);
            }
            m++;
        }
    }

    if (L > parity_len / 2) return -1; /* more errors than this parity can ever correct */

    /* 3. Chien search: roots of C(x) are at x = alpha^(-i) for codeword
     * position i (0 = highest-degree byte, i.e. codeword[0]). */
    int error_pos[256];
    size_t nerr = 0;
    for (size_t i = 0; i < n; i++) {
        /* position i in the codeword corresponds to exponent (n-1-i) in
         * the "distance from the end" convention Forney's formula below
         * also uses. */
        int inv_exp = (int)(n - 1 - i);
        uint8_t x_inv = gf_pow(2, -inv_exp < 0 ? -inv_exp % 255 + 255 : -inv_exp);
        /* evaluate C at x_inv */
        uint8_t val = 0;
        uint8_t xp = 1;
        for (size_t k = 0; k <= L; k++) {
            val ^= gf_mul(C[k], xp);
            xp = gf_mul(xp, x_inv);
        }
        if (val == 0) {
            if (nerr >= 256) return -1;
            error_pos[nerr++] = (int)i;
        }
    }
    if (nerr != L) return -1; /* Chien search didn't find exactly L roots -> uncorrectable */
    if (nerr == 0) return 0;

    /* 4. Error evaluator polynomial: Omega(x) = S(x)*C(x) mod x^parity_len */
    uint8_t omega[256];
    memset(omega, 0, sizeof(omega));
    for (size_t i = 0; i < parity_len; i++) {
        for (size_t j = 0; j <= L && i + j < parity_len; j++) {
            omega[i + j] ^= gf_mul(syn[i], C[j]);
        }
    }

    /* 5. Forney algorithm: error magnitude at each error position. */
    for (size_t e = 0; e < nerr; e++) {
        int i = error_pos[e];
        int inv_exp = (int)(n - 1 - (size_t)i);
        int xe = -inv_exp < 0 ? -inv_exp % 255 + 255 : -inv_exp;
        uint8_t x_inv = gf_pow(2, xe);

        /* Omega(x_inv) */
        uint8_t omega_val = 0, xp = 1;
        for (size_t k = 0; k < parity_len; k++) {
            omega_val ^= gf_mul(omega[k], xp);
            xp = gf_mul(xp, x_inv);
        }

        /* C'(x_inv): formal derivative in GF(2^m) keeps only odd-degree terms */
        uint8_t deriv_val = 0;
        xp = 1;
        for (size_t k = 1; k <= L; k += 2) {
            uint8_t term = gf_mul(C[k], gf_pow(x_inv, (int)k - 1));
            deriv_val ^= term;
        }
        (void)xp;

        if (deriv_val == 0) return -1; /* shouldn't happen for a valid locator */

        uint8_t x_inv_pow = gf_pow(2, (int)(n - 1 - (size_t)i)); /* x_i itself, not its inverse */
        uint8_t magnitude = gf_mul(x_inv_pow, gf_div(omega_val, deriv_val));

        codeword[i] ^= magnitude;
    }

    return (int)nerr;
}
