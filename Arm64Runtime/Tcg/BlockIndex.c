/** @file
  Guest-code range bookkeeping for a future QEMU embedding.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "BlockIndex.h"

// Inclusive endpoints permit a one-byte range ending at MAX_UINT64.
STATIC
BOOLEAN
RangeValid (
  IN UINT64  Start,
  IN UINT64  Length
  )
{
  return (Length != 0) && ((Length - 1) <= MAX_UINT64 - Start);
}

EFI_STATUS
EFIAPI
Arm64TcgBlockRecordSet (
  OUT ARM64_TCG_BLOCK_RECORD  *Record,
  IN  UINT64                   GuestStart,
  IN  UINT64                   GuestLength,
  IN  UINT64                   ContextKey,
  IN  UINTN                    Token
  )
{
  if ((Record == NULL) || !RangeValid (GuestStart, GuestLength)) {
    return EFI_INVALID_PARAMETER;
  }

  Record->GuestStart = GuestStart;
  Record->GuestLength = GuestLength;
  Record->ContextKey = ContextKey;
  Record->Token = Token;
  Record->Valid = TRUE;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Arm64TcgBlockInvalidate (
  IN OUT ARM64_TCG_BLOCK_RECORD  *Records,
  IN     UINTN                   Count,
  IN     UINT64                  GuestStart,
  IN     UINT64                  GuestLength,
  OUT    UINTN                   *Invalidated
  )
{
  UINTN   Index;
  UINT64  Last;
  UINT64  RecordLast;

  if (Invalidated == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *Invalidated = 0;
  if (((Records == NULL) && (Count != 0)) ||
      (Count > MAX_UINTN / sizeof (*Records)) ||
      !RangeValid (GuestStart, GuestLength))
  {
    return EFI_INVALID_PARAMETER;
  }

  // Validate all live records before changing any of them.
  for (Index = 0; Index < Count; ++Index) {
    if (Records[Index].Valid && !RangeValid (Records[Index].GuestStart, Records[Index].GuestLength)) {
      return EFI_INVALID_PARAMETER;
    }
  }

  Last = GuestStart + (GuestLength - 1);
  for (Index = 0; Index < Count; ++Index) {
    if (!Records[Index].Valid) {
      continue;
    }

    RecordLast = Records[Index].GuestStart + (Records[Index].GuestLength - 1);
    if ((Records[Index].GuestStart <= Last) && (GuestStart <= RecordLast)) {
      Records[Index].Valid = FALSE;
      ++*Invalidated;
    }
  }

  return EFI_SUCCESS;
}
