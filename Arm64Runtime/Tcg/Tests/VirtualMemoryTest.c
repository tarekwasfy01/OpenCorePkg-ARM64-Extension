/** @file
  Exercise stage-1 resolution against EFI-allocated guest RAM.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "../GuestVirtualMemory.h"

EFI_STATUS
EFIAPI
Arm64TcgTestVirtualMemory (
  IN EFI_BOOT_SERVICES *Services
  )
{
  EFI_PHYSICAL_ADDRESS Ram = 0;
  EFI_STATUS Status;
  ARM64_TCG_RUNTIME_CONFIG Memory;
  OcS1Config Translation = { 0, 12, 39, 0, 0, 0 };
  OcS1Result Result;
  UINT64 *Tables;
  VOID *Resolved;
  ARM64_TCG_RUNTIME *Runtime = NULL;
  ARM64_TCG_CPU_STATE Cpu;
  ARM64_TCG_EXIT Exit;
  CONST UINT32 Program[] = { 0xd2800542, 0xf9000002, 0xf9400001 };
  EFI_STATUS RunStatus;

  Services->SetMem (&Memory, sizeof (Memory), 0);
  Services->SetMem (&Cpu, sizeof (Cpu), 0);
  Status = Services->AllocatePages (AllocateAnyPages, EfiLoaderData, 5, &Ram);
  if (EFI_ERROR (Status)) return Status;
  Services->SetMem ((VOID *)(UINTN)Ram, 5 * EFI_PAGE_SIZE, 0);
  Tables = (UINT64 *)(UINTN)Ram;
  Tables[0] = 0x1000 | 3;
  Tables[0x1000 / 8] = 0x2000 | 3;
  Tables[0x2000 / 8 + 1] = 0x3000 | 3 | (1 << 10) | (1 << 7);
  Memory.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  Memory.StructureSize = sizeof (Memory);
  Memory.GuestRam = (VOID *)(UINTN)Ram;
  Memory.GuestRamSize = 5 * EFI_PAGE_SIZE;
  Memory.CodeCachePageCount = 1;
  Status = EFI_DEVICE_ERROR;
  if ((Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1234, 8, OcS1Read,
                                  &Resolved, &Result) != EFI_SUCCESS) ||
      (Resolved != (UINT8 *)(UINTN)Ram + 0x3234) || (Result.level != 3) ||
      (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1234, 8, OcS1Write,
                                  &Resolved, &Result) != EFI_NO_MAPPING) ||
      (Resolved != NULL) || (Result.status != OcS1Permission) ||
      (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1fff, 2, OcS1Read,
                                  &Resolved, &Result) != EFI_BAD_BUFFER_SIZE) ||
      (Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x2000, 1, OcS1Read,
                                  &Resolved, &Result) != EFI_NO_MAPPING) ||
      (Result.status != OcS1Translation)) {
    goto Finish;
  }
  Tables[0x2000 / 8 + 1] = 0x5000 | 3 | (1 << 10);
  if ((Arm64TcgResolveVirtualSpan (&Memory, &Translation, 0x1000, 1, OcS1Read,
                                  &Resolved, &Result) != EFI_BAD_BUFFER_SIZE) ||
      (Result.status != OcS1Physical)) {
    goto Finish;
  }
  // Execute actual guest instructions with translated fetches and data spans.
  Tables[0x2000 / 8 + 1] = 0x3000 | 3 | (1 << 10);
  Tables[0x2000 / 8 + 2] = 0x4000 | 3 | (1 << 10);
  Services->CopyMem ((UINT8 *)(UINTN)Ram + 0x3000, (VOID *)Program, sizeof (Program));
  Memory.GuestRamSize = 5 * EFI_PAGE_SIZE;
  RunStatus = Arm64TcgRuntimeCreate (&Memory, &Runtime);
  if (EFI_ERROR (RunStatus) ||
      EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, &Translation, NULL))) {
    goto Finish;
  }
  Cpu.Pc = 0x1000;
  Cpu.X[0] = 0x2000;
  for (UINTN Index = 0; Index < 3; ++Index) {
    RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (RunStatus) || Exit.InstructionCount != 1) goto Finish;
  }
  if ((Cpu.Pc != 0x100c) || (Cpu.X[1] != 42) || (Tables[0x4000 / 8] != 42)) goto Finish;
  Tables[0x2000 / 8 + 1] |= (1ULL << 53);
  Cpu.Pc = 0x1000;
  RunStatus = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (RunStatus) || Exit.Reason != Arm64TcgExitMemoryFault ||
      Exit.Far != 0x1000) goto Finish;
  if (EFI_ERROR (Arm64TcgRuntimeSetTranslation (Runtime, NULL, NULL))) goto Finish;
  Status = EFI_SUCCESS;
Finish:
  if (Runtime != NULL) {
    RunStatus = Arm64TcgRuntimeDestroy (&Runtime);
    if (EFI_ERROR (RunStatus)) Status = RunStatus;
  }
  {
    EFI_STATUS FreeStatus = Services->FreePages (Ram, 5);
    return EFI_ERROR (Status) ? Status : FreeStatus;
  }
}
