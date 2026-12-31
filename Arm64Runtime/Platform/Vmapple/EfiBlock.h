/*
 * Read-only EFI Block I/O adapter for VMApple firmware disks.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_VMAPPLE_EFI_BLOCK_H
#define OC_VMAPPLE_EFI_BLOCK_H
#include <Uefi.h>
#include <stddef.h>
#include <Protocol/BlockIo.h>

typedef struct {
  EFI_BLOCK_IO_PROTOCOL *disk[2]; /* 0 is root, 1 is auxiliary storage. */
  VOID *bounce;
  UINTN bounce_size;
} OcVmappleEfiDisk;

/* Buffers and protocols are caller-owned and must outlive the machine.
 * The bounce buffer must satisfy both devices' IoAlign requirements.
 */
EFI_STATUS
OcVmappleEfiDiskInit(OcVmappleEfiDisk *state, EFI_BLOCK_IO_PROTOCOL *root,
                     EFI_BLOCK_IO_PROTOCOL *aux, VOID *bounce, UINTN size);

/* Callback compatible with OcVmappleHost.read_disk. Reads may be unaligned.
 * Returns zero on missing media, range errors or any EFI I/O failure.
 */
int
OcVmappleEfiDiskRead(void *context, unsigned disk, UINT64 offset,
                     void *buffer, size_t length);
#endif
