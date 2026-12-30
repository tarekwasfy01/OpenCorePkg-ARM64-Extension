/** @file
  Bounded metadata index for guest code ranges. Code storage remains owned by
  the translator. This index does not replace QEMU's translation cache.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#ifndef ARM64_TCG_BLOCK_INDEX_H
#define ARM64_TCG_BLOCK_INDEX_H

#include <Uefi.h>

typedef struct {
  UINT64   GuestStart;
  UINT64   GuestLength;
  UINT64   ContextKey;
  UINTN    Token;
  BOOLEAN  Valid;
} ARM64_TCG_BLOCK_RECORD;

/** Insert or replace a record at a caller-selected slot. **/
EFI_STATUS
EFIAPI
Arm64TcgBlockRecordSet (
  OUT ARM64_TCG_BLOCK_RECORD  *Record,
  IN  UINT64                   GuestStart,
  IN  UINT64                   GuestLength,
  IN  UINT64                   ContextKey,
  IN  UINTN                    Token
  );

/**
  Mark every overlapping record invalid. The owner must reclaim or retire
  associated code separately, after ensuring no CPU is executing it.
**/
EFI_STATUS
EFIAPI
Arm64TcgBlockInvalidate (
  IN OUT ARM64_TCG_BLOCK_RECORD  *Records,
  IN     UINTN                   Count,
  IN     UINT64                  GuestStart,
  IN     UINT64                  GuestLength,
  OUT    UINTN                   *Invalidated
  );

#endif
