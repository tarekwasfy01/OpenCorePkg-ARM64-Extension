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

  if ((Address >= Config->GuestRamBase) &&
      (Address - Config->GuestRamBase < Config->GuestRamSize) &&
      (Length <= Config->GuestRamSize - (Address - Config->GuestRamBase))) {
    *HostAddress = (UINT8 *)Config->GuestRam + (UINTN)(Address - Config->GuestRamBase);
    return EFI_SUCCESS;
  }
  if ((Config->AuxRam != NULL) && (Address >= Config->AuxRamBase) &&
      (Address - Config->AuxRamBase < Config->AuxRamSize) &&
      (Length <= Config->AuxRamSize - (Address - Config->AuxRamBase))) {
    *HostAddress = (UINT8 *)Config->AuxRam + (UINTN)(Address - Config->AuxRamBase);
    return EFI_SUCCESS;
  }
  if ((Config->ConfigRam != NULL) && (Address >= Config->ConfigRamBase) &&
      (Address - Config->ConfigRamBase < Config->ConfigRamSize) &&
      (Length <= Config->ConfigRamSize - (Address - Config->ConfigRamBase))) {
    *HostAddress = (UINT8 *)Config->ConfigRam + (UINTN)(Address - Config->ConfigRamBase);
    return EFI_SUCCESS;
  }
  return EFI_BAD_BUFFER_SIZE;

}
