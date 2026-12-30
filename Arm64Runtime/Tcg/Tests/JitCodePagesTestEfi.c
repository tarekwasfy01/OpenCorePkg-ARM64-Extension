/** @file
  EFI fixture for the x86-64 JIT code-page lifecycle.

  The fixture executes native x86-64 bytes only. It does not execute ARM64 or
  exercise QEMU TCG.

  SPDX-License-Identifier: GPL-2.0-or-later
**/

#include <Uefi.h>

#include "../X64JitCodePages.h"

typedef UINT32 (EFIAPI *JIT_PROBE)(VOID);

STATIC
BOOLEAN
HasProtection (
  IN ARM64_X64_JIT_CODE_PAGES  *Code,
  IN UINT64                    Expected
  )
{
  UINT64      Attributes;
  EFI_STATUS  Status;

  Status = Code->Attributes->GetMemoryAttributes (
                              Code->Attributes,
                              Code->Base,
                              EFI_PAGE_SIZE,
                              &Attributes
                              );
  return !EFI_ERROR (Status) &&
         ((Attributes & (EFI_MEMORY_RP | EFI_MEMORY_RO | EFI_MEMORY_XP)) == Expected);
}

EFI_STATUS
EFIAPI
EfiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  ARM64_X64_JIT_CODE_PAGES  Code;
  UINT8                     *Buffer;
  EFI_STATUS                Status;
  EFI_STATUS                FreeStatus;
  STATIC CONST UINT8        Instructions[] = { 0xB8, 42, 0, 0, 0, 0xC3 };

  (VOID)ImageHandle;
  SystemTable->BootServices->SetMem (&Code, sizeof (Code), 0);
  Status = Arm64X64JitCodePagesAllocate (SystemTable->BootServices, &Code, 1);
  if (EFI_ERROR (Status)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL JIT page allocation\r\n");
    return Status;
  }

  if (!HasProtection (&Code, EFI_MEMORY_XP)) {
    Status = EFI_ACCESS_DENIED;
    goto Finish;
  }

  Buffer = (UINT8 *)(UINTN)Code.Base;
  SystemTable->BootServices->CopyMem (Buffer, (VOID *)Instructions, sizeof (Instructions));
  Status = Arm64X64JitCodePagesMakeExecutable (&Code);
  if (EFI_ERROR (Status) || !HasProtection (&Code, EFI_MEMORY_RO) ||
      (((JIT_PROBE)(UINTN)Code.Base) () != 42)) {
    Status = EFI_DEVICE_ERROR;
    goto Finish;
  }

  Status = Arm64X64JitCodePagesMakeWritable (&Code);
  if (EFI_ERROR (Status) || !HasProtection (&Code, EFI_MEMORY_XP)) {
    Status = EFI_ACCESS_DENIED;
    goto Finish;
  }

  Buffer[1] = 77;
  Status = Arm64X64JitCodePagesMakeExecutable (&Code);
  if (EFI_ERROR (Status) || !HasProtection (&Code, EFI_MEMORY_RO) ||
      (((JIT_PROBE)(UINTN)Code.Base) () != 77)) {
    Status = EFI_DEVICE_ERROR;
    goto Finish;
  }

Finish:
  FreeStatus = Arm64X64JitCodePagesFree (SystemTable->BootServices, &Code);
  if (EFI_ERROR (Status) || EFI_ERROR (FreeStatus)) {
    SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL JIT page lifecycle\r\n");
    return EFI_ABORTED;
  }

  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS X64 JIT code-page lifecycle\r\n");
  return EFI_SUCCESS;
}
