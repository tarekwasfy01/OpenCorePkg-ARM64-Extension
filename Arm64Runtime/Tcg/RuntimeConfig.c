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

  if (Config->AuxRam == NULL) {
    if ((Config->AuxRamBase != 0) || (Config->AuxRamSize != 0)) return EFI_INVALID_PARAMETER;
  } else {
    UINTN Aux = (UINTN)Config->AuxRam;
    if ((Aux & EFI_PAGE_MASK) || (Config->AuxRamBase & EFI_PAGE_MASK) ||
        (Config->AuxRamSize == 0) || (Config->AuxRamSize & EFI_PAGE_MASK) ||
        (Config->AuxRamSize > MAX_UINTN - Aux) ||
        (Config->AuxRamSize > MAX_UINT64 - Config->AuxRamBase))
      return EFI_INVALID_PARAMETER;
    if ((Aux < Base + Config->GuestRamSize && Base < Aux + Config->AuxRamSize) ||
        (Config->AuxRamBase < Config->GuestRamBase + Config->GuestRamSize &&
         Config->GuestRamBase < Config->AuxRamBase + Config->AuxRamSize))
      return EFI_INVALID_PARAMETER;
  }

  if (Config->ConfigRam == NULL) {
    if (Config->ConfigRamBase || Config->ConfigRamSize) return EFI_INVALID_PARAMETER;
  } else {
    UINTN C = (UINTN)Config->ConfigRam;
    UINT64 N = Config->ConfigRamSize;
    if ((C & EFI_PAGE_MASK) || (Config->ConfigRamBase & EFI_PAGE_MASK) ||
        !N || (N & EFI_PAGE_MASK) || N > MAX_UINTN - C ||
        N > MAX_UINT64 - Config->ConfigRamBase) return EFI_INVALID_PARAMETER;
    if ((C < Base + Config->GuestRamSize && Base < C + N) ||
        (Config->ConfigRamBase < Config->GuestRamBase + Config->GuestRamSize &&
         Config->GuestRamBase < Config->ConfigRamBase + N)) return EFI_INVALID_PARAMETER;
    if (Config->AuxRam &&
        ((C < (UINTN)Config->AuxRam + Config->AuxRamSize && (UINTN)Config->AuxRam < C + N) ||
         (Config->ConfigRamBase < Config->AuxRamBase + Config->AuxRamSize &&
          Config->AuxRamBase < Config->ConfigRamBase + N))) return EFI_INVALID_PARAMETER;
  }
  return EFI_SUCCESS;
}
