/* Internal little-endian EFI wire helpers. SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OC_EFI_BYTES_H
#define OC_EFI_BYTES_H
#include <stddef.h>
#include <stdint.h>
static inline int EfiSpan(size_t size, uint64_t start, uint64_t length)
{
    return start <= size && length <= size - (size_t)start;
}
static inline void EfiPut(uint8_t *p, uint64_t v, unsigned bytes)
{
    for (unsigned i = 0; i < bytes; ++i) p[i] = (uint8_t)(v >> (8*i));
}
static inline uint64_t EfiGet(const uint8_t *p, unsigned bytes)
{
    uint64_t v = 0;
    for (unsigned i = 0; i < bytes; ++i) v |= (uint64_t)p[i] << (8*i);
    return v;
}
/* EFI table CRC is computed with the CRC field cleared by the caller. */
static inline uint32_t EfiCrc(const uint8_t *p, size_t size)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < size; ++i) {
        crc ^= p[i];
        for (unsigned j = 0; j < 8; ++j)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    return ~crc;
}
static inline void EfiUpdateTableCrc(uint8_t *p, size_t size)
{
    EfiPut(p + 16, 0, 4);
    EfiPut(p + 16, EfiCrc(p, size), 4);
}
#endif
