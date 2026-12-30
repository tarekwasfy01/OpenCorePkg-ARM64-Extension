/*
 * Bounded PE32+ image loading for an ARM64 guest.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_ARM64_PE_IMAGE_H
#define OC_ARM64_PE_IMAGE_H
#include <stddef.h>
#include <stdint.h>

typedef enum {
    OcPeSuccess,
    OcPeInvalid,
    OcPeUnsupported,
    OcPeBufferTooSmall
} OcPeStatus;

typedef struct {
    uint64_t preferred_base;
    uint32_t image_size, header_size, entry_rva;
    uint32_t section_offset, section_count;
    uint32_t reloc_rva, reloc_size;
} OcPeImage;

/* Inspect untrusted file bytes. The caller must enforce image authorization
 * and signature policy before loading or executing the image. */
OcPeStatus OcPeInspect(const void *file, size_t file_size, OcPeImage *image);

/* Load into a distinct caller-owned buffer. guest_base is the guest virtual
 * address, never a host pointer. On failure discard the destination contents. */
OcPeStatus OcPeLoad(const void *file, size_t file_size, void *destination,
                    size_t capacity, uint64_t guest_base, OcPeImage *image);
#endif
