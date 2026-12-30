/*
 * PE32+ ARM64 EFI application loader. No imports or host execution.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "Arm64PeImage.h"

static uint16_t U16(const uint8_t *p)
{
    return (uint16_t)p[0] | (uint16_t)p[1] << 8;
}
static uint32_t U32(const uint8_t *p)
{
    return (uint32_t)U16(p) | (uint32_t)U16(p + 2) << 16;
}
static uint64_t U64(const uint8_t *p)
{
    return (uint64_t)U32(p) | (uint64_t)U32(p + 4) << 32;
}
static void Put64(uint8_t *p, uint64_t v)
{
    for (unsigned i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i));
}
static int Span(size_t size, size_t offset, size_t length)
{
    return offset <= size && length <= size - offset;
}
static int Overlap(uint32_t a, uint32_t an, uint32_t b, uint32_t bn)
{
    return an && bn && (uint64_t)a + an > b && (uint64_t)b + bn > a;
}
static uint32_t SectionSize(const uint8_t *s)
{
    uint32_t virtual_size = U32(s + 8), raw_size = U32(s + 16);
    return virtual_size > raw_size ? virtual_size : raw_size;
}
static int Mapped(const uint8_t *file, const OcPeImage *image,
                  uint32_t rva, uint32_t size)
{
    for (uint32_t i = 0; i < image->section_count; i++) {
        const uint8_t *s = file + image->section_offset + i * 40;
        uint32_t start = U32(s + 12), length = SectionSize(s);
        if (rva >= start && Span(length, rva - start, size)) return 1;
    }
    return 0;
}

OcPeStatus OcPeInspect(const void *bytes, size_t size, OcPeImage *out)
{
    const uint8_t *file = bytes;
    OcPeImage image = { 0 };
    if (!file || !out || !Span(size, 0, 64) || U16(file) != 0x5a4d)
        return OcPeInvalid;
    uint32_t pe = U32(file + 60);
    if (!Span(size, pe, 24) || U32(file + pe) != 0x4550) return OcPeInvalid;
    if (U16(file + pe + 4) != 0xaa64) return OcPeUnsupported;
    image.section_count = U16(file + pe + 6);
    uint16_t optional_size = U16(file + pe + 20);
    size_t opt = (size_t)pe + 24;
    if (!image.section_count || image.section_count > 96 ||
        optional_size < 112 || !Span(size, opt, optional_size)) return OcPeInvalid;
    const uint8_t *o = file + opt;
    if (U16(o) != 0x20b || U16(o + 68) != 10) return OcPeUnsupported;
    image.entry_rva = U32(o + 16);
    image.preferred_base = U64(o + 24);
    image.image_size = U32(o + 56);
    image.header_size = U32(o + 60);
    uint32_t directories = U32(o + 108);
    if (directories > 16 || directories > (optional_size - 112u) / 8u ||
        !image.image_size || image.image_size > 64u * 1024u * 1024u ||
        !image.header_size || image.header_size > image.image_size ||
        !Span(size, 0, image.header_size)) return OcPeInvalid;
    /* This loader has no import, TLS, or CLR runtime. */
    const unsigned unsupported[] = { 1, 9, 14 };
    for (unsigned i = 0; i < sizeof(unsupported) / sizeof(unsupported[0]); i++) {
        unsigned n = unsupported[i];
        if (n < directories && (U32(o + 112 + n * 8) || U32(o + 116 + n * 8)))
            return OcPeUnsupported;
    }
    if (directories > 5) {
        image.reloc_rva = U32(o + 112 + 5 * 8);
        image.reloc_size = U32(o + 116 + 5 * 8);
        if ((!image.reloc_rva) != (!image.reloc_size)) return OcPeInvalid;
    }
    size_t table = opt + optional_size;
    if (table > UINT32_MAX || !Span(size, table, image.section_count * 40u) ||
        !Span(image.header_size, table, image.section_count * 40u)) return OcPeInvalid;
    image.section_offset = (uint32_t)table;
    int executable_entry = 0;
    for (uint32_t i = 0; i < image.section_count; i++) {
        const uint8_t *s = file + table + i * 40;
        uint32_t rva = U32(s + 12), length = SectionSize(s);
        uint32_t raw = U32(s + 20), raw_size = U32(s + 16);
        if (!Span(image.image_size, rva, length) ||
            (length && rva < image.header_size) ||
            (raw_size && !Span(size, raw, raw_size))) return OcPeInvalid;
        for (uint32_t j = 0; j < i; j++) {
            const uint8_t *prior = file + table + j * 40;
            if (Overlap(rva, length, U32(prior + 12), SectionSize(prior)))
                return OcPeInvalid;
        }
        if ((U32(s + 36) & 0x20000000u) && image.entry_rva >= rva &&
            Span(length, image.entry_rva - rva, 4)) executable_entry = 1;
    }
    if (!executable_entry || (image.entry_rva & 3) ||
        (image.reloc_size && !Mapped(file, &image, image.reloc_rva, image.reloc_size)))
        return OcPeInvalid;
    *out = image;
    return OcPeSuccess;
}

OcPeStatus OcPeLoad(const void *bytes, size_t size, void *destination,
                    size_t capacity, uint64_t guest_base, OcPeImage *out)
{
    const uint8_t *file = bytes;
    uint8_t *dst = destination;
    OcPeImage image;
    OcPeStatus status = OcPeInspect(file, size, &image);
    if (status != OcPeSuccess) return status;
    if (!dst || !out) return OcPeInvalid;
    if (capacity < image.image_size) return OcPeBufferTooSmall;
    uintptr_t src = (uintptr_t)file, dest = (uintptr_t)dst;
    if (size > UINTPTR_MAX - src || image.image_size > UINTPTR_MAX - dest ||
        (src < dest + image.image_size && dest < src + size)) return OcPeInvalid;
    if (guest_base > UINT64_MAX - image.image_size) return OcPeInvalid;
    if (guest_base != image.preferred_base && !image.reloc_size) return OcPeUnsupported;
    for (uint32_t i = 0; i < image.image_size; i++) dst[i] = 0;
    for (uint32_t i = 0; i < image.header_size; i++) dst[i] = file[i];
    for (uint32_t i = 0; i < image.section_count; i++) {
        const uint8_t *s = file + image.section_offset + i * 40;
        uint32_t rva = U32(s + 12), raw_size = U32(s + 16), raw = U32(s + 20);
        for (uint32_t j = 0; j < raw_size; j++) dst[rva + j] = file[(size_t)raw + j];
    }
    /* Validate every relocation before applying any. Relocations may not
       modify their own directory, so the second pass sees identical records. */
    for (unsigned pass = 0; pass < 2; pass++) {
        size_t pos = 0;
        while (pos < image.reloc_size) {
            if (!Span(image.reloc_size, pos, 8)) return OcPeInvalid;
            const uint8_t *block = dst + image.reloc_rva + pos;
            uint32_t page = U32(block), block_size = U32(block + 4);
            if (block_size < 8 || (block_size & 1) ||
                !Span(image.reloc_size, pos, block_size)) return OcPeInvalid;
            for (uint32_t j = 8; j < block_size; j += 2) {
                uint16_t entry = U16(block + j);
                unsigned type = entry >> 12;
                if (!type) continue;
                if (type != 10) return OcPeUnsupported; /* IMAGE_REL_BASED_DIR64 */
                uint64_t target = (uint64_t)page + (entry & 0xfff);
                if (target > UINT32_MAX || !Mapped(file, &image, (uint32_t)target, 8) ||
                    Overlap((uint32_t)target, 8, image.reloc_rva, image.reloc_size))
                    return OcPeInvalid;
                if (pass) Put64(dst + target, U64(dst + target) + guest_base - image.preferred_base);
            }
            pos += block_size;
        }
    }
    *out = image;
    return OcPeSuccess;
}
