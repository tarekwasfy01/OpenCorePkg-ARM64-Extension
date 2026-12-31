/** @file
  No-op provider for standard OpenCore builds.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "BootProvider.h"

EFI_STATUS
OcArm64InstallBootProvider (
  IN EFI_HANDLE ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  (VOID)ImageHandle;
  (VOID)SystemTable;
  return EFI_SUCCESS;
}
