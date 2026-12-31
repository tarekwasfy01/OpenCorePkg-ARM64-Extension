/*
 * Minimal guest EFI system table and text-output service.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_EFI_CONSOLE_H
#define OC_EFI_CONSOLE_H
#include <stddef.h>
#include <stdint.h>

#define OC_EFI_SYSTEM_TABLE_SIZE 120u
#define OC_EFI_TEXT_OUTPUT_SIZE 80u
#define OC_EFI_CONSOLE_HVC 0x4f44u
#define OC_EFI_CONSOLE_MAX_CHARS 4096u

typedef struct {
    uint8_t *ram;
    size_t size;
    uint64_t system_table, text_output, trampoline;
} OcEfiConsole;

/* Addresses are guest flat physical offsets. The caller owns the RAM and
 * reserves three non-overlapping spans. No boot services are provided. */
int OcEfiConsoleInit(OcEfiConsole *console, void *ram, size_t size,
                     uint64_t system_table, uint64_t text_output, uint64_t trampoline);

/* The sink receives validated UTF-16 code units, excluding the terminator.
 * It must consume the data synchronously. */
typedef void (*OcEfiConsoleSink)(void *context, const uint16_t *text, size_t length);
uint64_t OcEfiConsoleOutput(const OcEfiConsole *console, uint64_t this_pointer,
                            uint64_t string, OcEfiConsoleSink sink, void *context);
/* Dispatch only an HVC from the configured trampoline. Return 0 for an
 * unrelated exit. On success update X0 with EFI_STATUS. PC is post-HVC. */
int OcEfiConsoleDispatch(const OcEfiConsole *console, uint64_t pc, uint64_t esr,
                         uint64_t *x0, uint64_t x1, OcEfiConsoleSink sink, void *context);
#endif
