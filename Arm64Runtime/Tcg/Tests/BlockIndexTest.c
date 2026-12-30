/** @file
  Regression checks for guest-code range invalidation.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "../BlockIndex.h"

EFI_STATUS
EFIAPI
Arm64TcgTestBlockIndex (
  VOID
  )
{
  ARM64_TCG_BLOCK_RECORD  Records[3];
  UINTN                   Count;

  if (EFI_ERROR (Arm64TcgBlockRecordSet (&Records[0], 0x1000, 0x20, 1, 10)) ||
      EFI_ERROR (Arm64TcgBlockRecordSet (&Records[1], 0x1010, 0x20, 2, 20)) ||
      EFI_ERROR (Arm64TcgBlockRecordSet (&Records[2], 0x1030, 0x10, 1, 30))) {
    return EFI_DEVICE_ERROR;
  }

  // A byte at the end of both first records must invalidate both contexts.
  if (EFI_ERROR (Arm64TcgBlockInvalidate (Records, 3, 0x101F, 1, &Count)) ||
      (Count != 2) || Records[0].Valid || Records[1].Valid || !Records[2].Valid) {
    return EFI_DEVICE_ERROR;
  }

  if (EFI_ERROR (Arm64TcgBlockInvalidate (Records, 3, 0x102F, 1, &Count)) ||
      (Count != 0) || !Records[2].Valid ||
      (Arm64TcgBlockRecordSet (&Records[0], MAX_UINT64, 2, 0, 0) != EFI_INVALID_PARAMETER) ||
      (Arm64TcgBlockInvalidate (Records, 3, 0, 0, &Count) != EFI_INVALID_PARAMETER)) {
    return EFI_DEVICE_ERROR;
  }

  if (EFI_ERROR (Arm64TcgBlockRecordSet (&Records[0], MAX_UINT64, 1, 0, 0)) ||
      EFI_ERROR (Arm64TcgBlockInvalidate (Records, 3, MAX_UINT64, 1, &Count)) ||
      (Count != 1) || Records[0].Valid) {
    return EFI_DEVICE_ERROR;
  }

  // Corrupt metadata must not cause partial invalidation.
  Records[1].Valid = TRUE;
  Records[1].GuestLength = 0;
  if ((Arm64TcgBlockInvalidate (Records, 3, 0x1030, 1, &Count) != EFI_INVALID_PARAMETER) ||
      (Count != 0) || !Records[2].Valid) {
    return EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}
