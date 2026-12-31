/*
 * EFI Block I/O adapter regression using two synthetic media.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "EfiBlock.h"

static _Alignas(4096) UINT8 Bounce[4096];
static UINT8 Output[5000];
static EFI_BLOCK_IO_MEDIA Media[2];
static EFI_BLOCK_IO_PROTOCOL Disks[2];
static UINTN Calls;
static BOOLEAN FailRead;

static EFI_STATUS EFIAPI
Read(EFI_BLOCK_IO_PROTOCOL *This, UINT32 id, EFI_LBA lba, UINTN size, VOID *buffer)
{
  UINTN i;
  UINT8 salt = This == &Disks[0] ? 0x11 : 0x22;
  if (FailRead || id != This->Media->MediaId || buffer != Bounce ||
      size % 512 || !size || lba + size / 512 > 32) return EFI_DEVICE_ERROR;
  ++Calls;
  for (i = 0; i < size; ++i) ((UINT8 *)buffer)[i] = (UINT8)((lba * 512 + i) ^ salt);
  return EFI_SUCCESS;
}

EFI_STATUS EFIAPI
OcTestVmappleEfiDisk(VOID)
{
  OcVmappleEfiDisk state;
  UINTN i;
  for (i = 0; i < 2; ++i) {
    Media[i].MediaPresent = TRUE;
    Media[i].MediaId = (UINT32)(10 + i);
    Media[i].BlockSize = 512;
    Media[i].IoAlign = 4096;
    Media[i].LastBlock = 31;
    Disks[i].Media = &Media[i];
    Disks[i].ReadBlocks = Read;
  }
  Calls = 0;
  FailRead = FALSE;
  if (EFI_ERROR(OcVmappleEfiDiskInit(&state, &Disks[0], &Disks[1], Bounce, sizeof(Bounce))) ||
      !OcVmappleEfiDiskRead(&state, 0, 509, Output, sizeof(Output)) || Calls != 2)
    return EFI_DEVICE_ERROR;
  for (i = 0; i < sizeof(Output); ++i)
    if (Output[i] != (UINT8)((i + 509) ^ 0x11)) return EFI_DEVICE_ERROR;
  if (!OcVmappleEfiDiskRead(&state, 1, 0, Output, 1) || Output[0] != 0x22 ||
      OcVmappleEfiDiskRead(&state, 2, 0, Output, 1) ||
      OcVmappleEfiDiskRead(&state, 0, 16383, Output, 2) ||
      OcVmappleEfiDiskRead(&state, 0, MAX_UINT64, Output, 2))
    return EFI_DEVICE_ERROR;
  FailRead = TRUE;
  if (OcVmappleEfiDiskRead(&state, 0, 0, Output, 1)) return EFI_DEVICE_ERROR;
  Media[1].MediaPresent = FALSE;
  if (!EFI_ERROR(OcVmappleEfiDiskInit(&state, &Disks[0], &Disks[1], Bounce, sizeof(Bounce))))
    return EFI_DEVICE_ERROR;
  return EFI_SUCCESS;
}
