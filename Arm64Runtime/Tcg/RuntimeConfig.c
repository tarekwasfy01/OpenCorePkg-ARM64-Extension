/** @file
  Validate the bounded memory contract for the ARM64 runtime.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include "Arm64TcgRuntime.h"

EFI_STATUS
EFIAPI
Arm64TcgValidateConfig (
  IN CONST ARM64_TCG_RUNTIME_CONFIG  *Config
  )
{
  UINTN  Base;

  if ((Config == NULL) || (Config->AbiVersion != ARM64_TCG_RUNTIME_ABI_VERSION) ||
      (Config->StructureSize != sizeof (*Config)) || (Config->GuestRam == NULL) ||
      (Config->GuestRamSize == 0) || (Config->CodeCachePageCount == 0) ||
      (Config->Reserved != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Base = (UINTN)Config->GuestRam;
  if (((Base & EFI_PAGE_MASK) != 0) || ((Config->GuestRamSize & EFI_PAGE_MASK) != 0) ||
      ((Config->GuestRamBase & EFI_PAGE_MASK) != 0) ||
      (Config->GuestRamSize > MAX_UINT64 - Config->GuestRamBase) ||
      (Config->GuestRamSize > MAX_UINTN - Base)) {
    return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}
