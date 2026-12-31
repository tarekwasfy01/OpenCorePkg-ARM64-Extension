/** @file
  Resolve one virtual span through the bounded stage-1 walker.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "GuestVirtualMemory.h"
#include "GuestMemory.h"

static int
ReadTable (void *Context, uint64_t Address, uint64_t *Value)
{
  CONST ARM64_TCG_RUNTIME_CONFIG *Memory = Context;
  CONST UINT8 *Bytes;
  uint64_t Data = 0;
  if (Address > Memory->GuestRamSize || Memory->GuestRamSize - Address < 8) {
    return 0;
  }
  Bytes = (CONST UINT8 *)Memory->GuestRam + (UINTN)Address;
  for (UINTN Index = 0; Index < 8; ++Index) {
    Data |= (uint64_t)Bytes[Index] << (Index * 8);
  }
  *Value = Data;
  return 1;
}

EFI_STATUS
EFIAPI
Arm64TcgTranslateAddress (IN CONST ARM64_TCG_RUNTIME_CONFIG *Memory,
                          IN CONST OcS1Config *Translation, IN UINT64 Address,
                          IN OcS1Access Access, OUT OcS1Result *Result)
{
  if (Result == NULL || EFI_ERROR (Arm64TcgValidateConfig (Memory)))
    return EFI_INVALID_PARAMETER;
  return OcS1Translate (Translation, Address, Access, ReadTable, (VOID *)Memory, Result) == OcS1Ok
         ? EFI_SUCCESS : EFI_NO_MAPPING;
}

EFI_STATUS
EFIAPI
Arm64TcgResolveVirtualSpan (
  IN  CONST ARM64_TCG_RUNTIME_CONFIG  *Memory,
  IN  CONST OcS1Config                 *Translation,
  IN  UINT64                          Address,
  IN  UINTN                           Length,
  IN  OcS1Access                      Access,
  OUT VOID                            **HostAddress,
  OUT OcS1Result                     *Result
  )
{
  EFI_STATUS Status;
  if ((HostAddress == NULL) || (Result == NULL)) {
    return EFI_INVALID_PARAMETER;
  }
  *HostAddress = NULL;
  Result->status = OcS1InvalidConfig;
  Result->physical = 0;
  Result->contiguous = 0;
  Result->level = 0;
  Status = Arm64TcgValidateConfig (Memory);
  if (EFI_ERROR (Status) || (Length == 0)) {
    return EFI_INVALID_PARAMETER;
  }
  if (OcS1Translate (Translation, Address, Access, ReadTable, (VOID *)Memory, Result) != OcS1Ok) {
    return EFI_NO_MAPPING;
  }
  if (Length > Result->contiguous) {
    return EFI_BAD_BUFFER_SIZE;
  }
  Status = Arm64TcgResolveSpan (Memory, Result->physical, Length, HostAddress);
  if (EFI_ERROR (Status)) {
    Result->status = OcS1Physical;
  }
  return Status;
}
