/** @file
  W^X page management for the future x86-64 TCG JIT cache.

  This module manages page permissions only. It does not generate code, flush
  translated blocks, or execute ARM64 instructions.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include "X64JitCodePages.h"

STATIC EFI_GUID mMemoryAttributeGuid = EFI_MEMORY_ATTRIBUTE_PROTOCOL_GUID;

EFI_STATUS
EFIAPI
Arm64X64JitCodePagesMakeWritable (
  IN OUT ARM64_X64_JIT_CODE_PAGES  *Code
  )
{
  EFI_STATUS  Status;
  UINT64      Length;

  if ((Code == NULL) || (Code->Attributes == NULL) || (Code->PageCount == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Length = (UINT64)Code->PageCount << EFI_PAGE_SHIFT;
  Status = Code->Attributes->SetMemoryAttributes (
                             Code->Attributes,
                             Code->Base,
                             Length,
                             EFI_MEMORY_XP
                             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return Code->Attributes->ClearMemoryAttributes (
                            Code->Attributes,
                            Code->Base,
                            Length,
                            EFI_MEMORY_RO
                            );
}

EFI_STATUS
EFIAPI
Arm64X64JitCodePagesMakeExecutable (
  IN OUT ARM64_X64_JIT_CODE_PAGES  *Code
  )
{
  EFI_STATUS  Status;
  UINT64      Length;

  if ((Code == NULL) || (Code->Attributes == NULL) || (Code->PageCount == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Length = (UINT64)Code->PageCount << EFI_PAGE_SHIFT;
  Status = Code->Attributes->SetMemoryAttributes (
                             Code->Attributes,
                             Code->Base,
                             Length,
                             EFI_MEMORY_RO
                             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return Code->Attributes->ClearMemoryAttributes (
                            Code->Attributes,
                            Code->Base,
                            Length,
                            EFI_MEMORY_XP
                            );
}

EFI_STATUS
EFIAPI
Arm64X64JitCodePagesFree (
  IN     EFI_BOOT_SERVICES        *Services,
  IN OUT ARM64_X64_JIT_CODE_PAGES *Code
  )
{
  EFI_STATUS  Status;

  if ((Services == NULL) || (Code == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (Code->PageCount == 0) {
    return EFI_SUCCESS;
  }

  Status = Arm64X64JitCodePagesMakeWritable (Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Services->FreePages (Code->Base, Code->PageCount);
  if (!EFI_ERROR (Status)) {
    Code->Attributes = NULL;
    Code->Base      = 0;
    Code->PageCount = 0;
  }

  return Status;
}

EFI_STATUS
EFIAPI
Arm64X64JitCodePagesAllocate (
  IN  EFI_BOOT_SERVICES        *Services,
  OUT ARM64_X64_JIT_CODE_PAGES *Code,
  IN  UINTN                     PageCount
  )
{
  EFI_MEMORY_ATTRIBUTE_PROTOCOL  *Attributes;
  EFI_PHYSICAL_ADDRESS           Base;
  EFI_STATUS                     Status;

  if ((Services == NULL) || (Code == NULL) || (PageCount == 0) ||
      (PageCount > (MAX_UINTN >> EFI_PAGE_SHIFT))) {
    return EFI_INVALID_PARAMETER;
  }

  if (Code->PageCount != 0) {
    return EFI_ALREADY_STARTED;
  }

  Status = Services->LocateProtocol (
                      &mMemoryAttributeGuid,
                      NULL,
                      (VOID **)&Attributes
                      );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Base   = 0;
  Status = Services->AllocatePages (
                      AllocateAnyPages,
                      EfiLoaderData,
                      PageCount,
                      &Base
                      );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Code->Attributes = Attributes;
  Code->Base       = Base;
  Code->PageCount  = PageCount;
  Status           = Arm64X64JitCodePagesMakeWritable (Code);
  if (EFI_ERROR (Status)) {
    if (!EFI_ERROR (Services->FreePages (Base, PageCount))) {
      Code->Attributes = NULL;
      Code->Base       = 0;
      Code->PageCount  = 0;
    }
  }

  return Status;
}
