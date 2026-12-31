/*
 * Guest EFI boot-services table and bounded memory-service dispatch.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_EFI_BOOT_SERVICES_H
#define OC_EFI_BOOT_SERVICES_H
#include "Console.h"
#include "Memory.h"

#define OC_EFI_BOOT_TABLE_SIZE 376u
#define OC_EFI_BOOT_HVC 0x4f45u
#define OC_EFI_BOOT_STUB_COUNT 8u
#define OC_EFI_BOOT_STUB_BYTES (OC_EFI_BOOT_STUB_COUNT * 8u)

typedef struct {
    OcEfiConsole *console;
    OcEfiMemory *memory;
    uint64_t table, stubs, image_handle, loaded_image;
} OcEfiBoot;

/* The caller reserves table and stubs outside the allocation arena. */
int OcEfiBootInit(OcEfiBoot *boot, OcEfiConsole *console, OcEfiMemory *memory,
                   uint64_t table, uint64_t stubs, uint64_t image_handle);
/* Publish the loaded-image protocol in reserved guest memory. */
int OcEfiBootLoadedImage(OcEfiBoot *boot, uint64_t address, uint64_t image_base,
                         uint64_t image_size, uint64_t options, uint32_t options_size);
/* Registers contain X0..X4 on entry; X0 receives EFI_STATUS. Return 0 for
 * unrelated exits. Successful ExitBootServices freezes the guest allocator
 * and leaves host EFI boot services untouched. */
int OcEfiBootDispatch(OcEfiBoot *boot, uint64_t pc, uint64_t esr, uint64_t regs[5]);
#endif
