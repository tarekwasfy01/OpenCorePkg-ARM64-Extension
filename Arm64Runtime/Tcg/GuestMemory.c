/** @file
  Resolve guest physical addresses without unchecked pointer arithmetic.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "GuestMemory.h"

EFI_STATUS
EFIAPI
Arm64TcgResolveSpan (
  IN  CONST ARM64_TCG_RUNTIME_CONFIG  *Config,
  IN  UINT64                           Address,
  IN  UINTN                            Length,
  OUT VOID                             **HostAddress
  )
{
  EFI_STATUS  Status;

  if (HostAddress == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *HostAddress = NULL;
  Status = Arm64TcgValidateConfig (Config);
  if (EFI_ERROR (Status) || (Length == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((Address < Config->GuestRamBase) ||
      (Address - Config->GuestRamBase >= Config->GuestRamSize) ||
      (Length > Config->GuestRamSize - (Address - Config->GuestRamBase))) {
    return EFI_BAD_BUFFER_SIZE;
  }

  *HostAddress = (UINT8 *)Config->GuestRam + (UINTN)(Address - Config->GuestRamBase);
  return EFI_SUCCESS;
}
