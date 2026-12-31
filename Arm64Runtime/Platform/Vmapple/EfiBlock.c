/*
 * Bounded, synchronous EFI Block I/O reads for the VMApple BDIF device.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "EfiBlock.h"

static int
Valid(EFI_BLOCK_IO_PROTOCOL *disk, VOID *bounce, UINTN size)
{
  EFI_BLOCK_IO_MEDIA *m;
  UINTN align;
  if (!disk || !disk->ReadBlocks || !(m = disk->Media) || !m->MediaPresent ||
      !m->BlockSize || m->BlockSize > size || size % m->BlockSize) return 0;
  align = m->IoAlign;
  return align <= 1 || (!(align & (align - 1)) && !((UINTN)bounce & (align - 1)));
}

EFI_STATUS
OcVmappleEfiDiskInit(OcVmappleEfiDisk *state, EFI_BLOCK_IO_PROTOCOL *root,
                     EFI_BLOCK_IO_PROTOCOL *aux, VOID *bounce, UINTN size)
{
  if (!state || !bounce || !size || !Valid(root, bounce, size) ||
      (aux && !Valid(aux, bounce, size))) return EFI_INVALID_PARAMETER;
  state->disk[0] = root;
  state->disk[1] = aux;
  state->bounce = bounce;
  state->bounce_size = size;
  return EFI_SUCCESS;
}

int
OcVmappleEfiDiskRead(void *context, unsigned disk, UINT64 offset,
                     void *buffer, size_t length)
{
  OcVmappleEfiDisk *state = context;
  EFI_BLOCK_IO_PROTOCOL *io;
  EFI_BLOCK_IO_MEDIA *m;
  UINT8 *out = buffer, *bounce;
  UINT64 lba, last;
  UINTN block, start, part, read_size, capacity, i;
  if (!state || disk >= 2 || (!buffer && length) || !state->bounce) return 0;
  io = state->disk[disk];
  if (!Valid(io, state->bounce, state->bounce_size)) return 0;
  if (!length) return 1;
  if ((UINT64)(length - 1) > MAX_UINT64 - offset) return 0;
  m = io->Media;
  block = m->BlockSize;
  lba = offset / block;
  last = (offset + length - 1) / block;
  if (last > m->LastBlock) return 0;
  bounce = state->bounce;
  capacity = state->bounce_size;
  while (length) {
    start = (UINTN)(offset % block);
    part = capacity - start;
    if (part > length) part = length;
    read_size = ((start + part - 1) / block + 1) * block;
    if (EFI_ERROR(io->ReadBlocks(io, m->MediaId, lba, read_size, bounce))) return 0;
    for (i = 0; i < part; ++i) out[i] = bounce[start + i];
    out += part;
    length -= part;
    if (length) {
      offset += part;
      lba = offset / block;
    }
  }
  return 1;
}
