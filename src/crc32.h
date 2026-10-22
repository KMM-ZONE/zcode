#ifndef ZCODE_CRC32_H
#define ZCODE_CRC32_H

#include <stdint.h>
#include <stddef.h>

uint32_t crc32_compute(const uint8_t *data, size_t len);

#endif
