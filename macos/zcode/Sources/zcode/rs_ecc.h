#ifndef ZCODE_RS_ECC_H
#define ZCODE_RS_ECC_H

#include <stdint.h>
#include <stddef.h>

/* Reed-Solomon over GF(256), primitive polynomial 0x11d (same field QR
 * codes use), primitive element 2, first consecutive root 0 — a standard,
 * conventional choice, not a novel one. Pure math, fully deterministic:
 * this is the piece of the project I can actually prove correct in this
 * sandbox (see tests/golden_test.c, which encodes, corrupts bytes up to
 * the stated correction capacity, and verifies exact recovery).
 *
 * data_len + parity_len must be <= 255 (GF(256) codeword length limit).
 * Corrects up to floor(parity_len / 2) byte errors at unknown positions.
 */

/* out must be at least data_len + parity_len bytes; the first data_len
 * bytes of out are the original data unchanged, followed by parity_len
 * parity bytes ("systematic" encoding). */
void rs_encode(const uint8_t *data, size_t data_len, size_t parity_len, uint8_t *out);

/* codeword is data_len + parity_len bytes, modified in place to correct
 * any correctable errors. Returns the number of errors corrected (0 if
 * already clean), or -1 if the errors exceed what parity_len can correct
 * (ZCODE_ERR_UNRECOVERABLE at the zcode.h layer). */
int rs_decode(uint8_t *codeword, size_t data_len, size_t parity_len);

#endif
