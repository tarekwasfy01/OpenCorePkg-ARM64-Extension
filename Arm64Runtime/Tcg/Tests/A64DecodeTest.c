/** @file
  Exercise the imported QEMU decoder through the EFI adapter.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "../Qemu/Decode/A64Decode.h"

EFI_STATUS
EFIAPI
Arm64TcgTestA64Decode (
  VOID
  )
{
  OC_A64_DECODED  D;

  if (EFI_ERROR (OcA64Decode (0x91000442, &D)) ||
      (D.Kind != OcA64Add) || (D.Rd != 2) || (D.Rn != 2) ||
      (D.Immediate != 1) || (D.Width != 64)) {
    return EFI_DEVICE_ERROR;
  }

  if (EFI_ERROR (OcA64Decode (0xB1000442, &D)) ||
      (D.Kind != OcA64Adds) || (D.Immediate != 1)) {
    return EFI_DEVICE_ERROR;
  }

  if (EFI_ERROR (OcA64Decode (0x54000101, &D)) ||
      (D.Kind != OcA64BCond) || (D.Auxiliary != 1)) {
    return EFI_DEVICE_ERROR;
  }

  if (EFI_ERROR (OcA64Decode (0xF9400085, &D)) ||
      (D.Kind != OcA64Ldr) || (D.Rd != 5) || (D.Rn != 4) ||
      (D.Width != 3) || (D.Writeback != 0) || (D.Sign != 0)) {
    return EFI_DEVICE_ERROR;
  }

  if (EFI_ERROR (OcA64Decode (0xF9000063, &D)) ||
      (D.Kind != OcA64Str) || (D.Rd != 3) || (D.Rn != 3) || (D.Width != 3)) {
    return EFI_DEVICE_ERROR;
  }

  if (EFI_ERROR (OcA64Decode (0xD2800020, &D)) ||
      (D.Kind != OcA64Movz) || (D.Rd != 0) || (D.Immediate != 1) || (D.Width != 64)) {
    return EFI_DEVICE_ERROR;
  }

  if ((OcA64Decode (0xD503201F, &D) != EFI_SUCCESS) || (D.Kind != OcA64Nop) ||
      (OcA64Decode (0xD4400000, &D) != EFI_UNSUPPORTED) ||
      (OcA64Decode (0, NULL) != EFI_INVALID_PARAMETER)) {
    return EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}
