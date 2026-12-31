/*
 * Guest EFI page allocator and memory-map state.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_EFI_MEMORY_H
#define OC_EFI_MEMORY_H
#include <stddef.h>
#include <stdint.h>

#define OC_EFI_MAX_ALLOCATIONS 128u
#define OC_EFI_PAGE_SIZE UINT64_C(4096)
#define OC_EFI_DESCRIPTOR_SIZE 40u
#define OC_EFI_SUCCESS UINT64_C(0)
#define OC_EFI_INVALID UINT64_C(0x8000000000000002)
#define OC_EFI_UNSUPPORTED UINT64_C(0x8000000000000003)
#define OC_EFI_BUFFER_TOO_SMALL UINT64_C(0x8000000000000005)
#define OC_EFI_OUT_OF_RESOURCES UINT64_C(0x8000000000000009)
#define OC_EFI_NOT_FOUND UINT64_C(0x800000000000000e)

typedef struct {
    uint64_t base, pages;
    uint32_t type;
    uint8_t pool;
} OcEfiAllocation;

typedef struct {
    uint64_t base, pages, key;
    size_t count;
    int exited;
    OcEfiAllocation allocations[OC_EFI_MAX_ALLOCATIONS];
} OcEfiMemory;

/* The arena is reserved exclusively for guest allocations. */
int OcEfiMemoryInit(OcEfiMemory *m, uint64_t base, uint64_t pages);
uint64_t OcEfiAllocate(OcEfiMemory *m, unsigned policy, uint32_t type,
                       uint64_t pages, uint64_t *address, int pool);
uint64_t OcEfiFree(OcEfiMemory *m, uint64_t address, uint64_t pages, int pool);
/* Emit little-endian EFI_MEMORY_DESCRIPTOR entries. A short buffer receives
 * the required byte count and no descriptors. */
uint64_t OcEfiMemoryMap(const OcEfiMemory *m, void *buffer, size_t *bytes, uint64_t *key);
uint64_t OcEfiExitBootServices(OcEfiMemory *m, uint64_t key);
#endif
