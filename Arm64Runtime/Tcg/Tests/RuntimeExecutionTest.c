/** @file
  Verify the limited EFI runtime using guest instruction bytes and CPU state.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "../Arm64TcgRuntime.h"

typedef struct {
  UINT64  Initial[4];
  UINT32  Instructions[8];
  UINT64  Expected[4];
  UINT64  ExpectedNzcv;
} QEMU_REFERENCE_CASE;

#include "QemuReference.inc"

UINTN mRuntimeFailureStage;

EFI_STATUS
EFIAPI
Arm64TcgTestRuntimeExecution (
  IN EFI_BOOT_SERVICES  *Services
  )
{
  STATIC CONST UINT32 Program[] = {
    0xD2800020, // MOVZ X0, #1
    0x91000400, // ADD X0, X0, #1
    0xD1000400, // SUB X0, X0, #1
    0xD4400000  // HLT, currently unsupported
  };
  STATIC CONST UINT32 Stores[] = { 0x39000083, 0x79000083, 0xB9000083, 0xF9000083 };
  STATIC CONST UINT32 Loads[] = {
    0x39400085, 0x79400085, 0xB9400085, 0xF9400085,
    0x39800085, 0x39C00085, 0x79800085, 0x79C00085, 0xB9800085
  };
  STATIC CONST UINT64 LoadExpected[] = {
    0xFF, 0x80FF, 0x800080FF, 0x88776655800080FFULL,
    0xFFFFFFFFFFFFFFFFULL, 0x00000000FFFFFFFFULL,
    0xFFFFFFFFFFFF80FFULL, 0x00000000FFFF80FFULL, 0xFFFFFFFF800080FFULL
  };
  STATIC CONST UINT32 CompareBranches[] = {
    0x34000045, // CBZ W5, +8
    0xB5000045, // CBNZ X5, +8
    0xB6F80045, // TBZ X5, #63, +8
    0xB7F80045  // TBNZ X5, #63, +8
  };
  STATIC CONST UINT64 CompareValues[] = { 0x100000000ULL, 0x100000000ULL, 0, 0x8000000000000000ULL };
  STATIC CONST UINT64 CompareNotTaken[] = { 1, 0, 0x8000000000000000ULL, 0 };
  ARM64_TCG_RUNTIME_CONFIG Config;
  ARM64_TCG_RUNTIME        *Runtime;
  ARM64_TCG_CPU_STATE      Cpu;
  ARM64_TCG_EXIT           Exit;
  EFI_PHYSICAL_ADDRESS     Ram;
  EFI_STATUS               Status;
  EFI_STATUS               Result;
  UINT32                   Replacement;
  UINT64                   Data;
  UINTN                    Index;
  UINTN                    Register;
  UINTN                    Flags;
  UINTN                    Condition;

  Ram = 0;
  Runtime = NULL;
  Status = Services->AllocatePages (AllocateAnyPages, EfiLoaderData, 1, &Ram);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Services->SetMem ((VOID *)(UINTN)Ram, EFI_PAGE_SIZE, 0);
  Services->CopyMem ((VOID *)(UINTN)Ram, (VOID *)Program, sizeof (Program));
  Services->SetMem (&Config, sizeof (Config), 0);
  Config.AbiVersion = ARM64_TCG_RUNTIME_ABI_VERSION;
  Config.StructureSize = sizeof (Config);
  Config.GuestRam = (VOID *)(UINTN)Ram;
  Config.GuestRamSize = EFI_PAGE_SIZE;
#ifdef OC_ARM64_QEMU_TCG
  Config.CodeCachePageCount = 2;
#else
  Config.CodeCachePageCount = 1;
#endif
  Result = Arm64TcgRuntimeCreate (&Config, &Runtime);
  if (EFI_ERROR (Result)) {
    Services->FreePages (Ram, 1);
    return Result;
  }

#ifdef OC_ARM64_QEMU_TCG
  {
    ARM64_TCG_RUNTIME *Other = NULL;
    if ((Arm64TcgRuntimeCreate (&Config, &Other) != EFI_ALREADY_STARTED) || (Other != NULL)) {
      goto Finish;
    }
  }
#endif
  Services->SetMem (&Cpu, sizeof (Cpu), 0);
  Cpu.Pstate = 0xA0000000;
  Result = EFI_DEVICE_ERROR;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 2, &Exit);
  if (EFI_ERROR (Status) || (Exit.Reason != Arm64TcgExitInstructionLimit) ||
      (Exit.InstructionCount != 2) || (Cpu.Pc != 8) || (Cpu.X[0] != 2) ||
      (Cpu.Pstate != 0xA0000000)) {
    goto Finish;
  }

  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Exit.Reason != Arm64TcgExitBlockComplete) ||
      (Exit.InstructionCount != 1) || (Cpu.Pc != 12) || (Cpu.X[0] != 1)) {
    goto Finish;
  }

  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Exit.Reason != Arm64TcgExitUnsupportedInstruction) ||
      (Exit.InstructionCount != 0) || (Cpu.Pc != 12)) {
    goto Finish;
  }

  // Replacing guest code must affect the next execution.
  Replacement = 0xD28000E0; // MOVZ X0, #7
  Services->CopyMem ((VOID *)(UINTN)Ram, &Replacement, sizeof (Replacement));
  Cpu.Pc = 0;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (Status) || (Cpu.X[0] != 7) || (Cpu.Pc != 4)) {
    goto Finish;
  }

  Replacement = 0x17FFFFFF; // B #-4
  Services->CopyMem ((VOID *)(UINTN)(Ram + 4), &Replacement, sizeof (Replacement));
  Cpu.Pc = 0;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Exit.Reason != Arm64TcgExitBlockComplete) ||
      (Exit.InstructionCount != 2) || (Cpu.Pc != 0) || (Cpu.X[0] != 7)) {
    goto Finish;
  }

  Replacement = 0x14000003; // B #12
  Services->CopyMem ((VOID *)(UINTN)(Ram + 4), &Replacement, sizeof (Replacement));
  Cpu.Pc = 4;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Exit.InstructionCount != 1) || (Cpu.Pc != 16)) {
    goto Finish;
  }

  Replacement = 0xF9000083; // STR X3, [X4]
  Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), &Replacement, sizeof (Replacement));
  Replacement = 0xF9400085; // LDR X5, [X4]
  Services->CopyMem ((VOID *)(UINTN)(Ram + 0x44), &Replacement, sizeof (Replacement));
  Cpu.Pc = 0x40;
  Cpu.X[3] = 0xFEDCBA9876543210ULL;
  Cpu.X[4] = 0x100;
  Cpu.X[5] = 0;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  Services->CopyMem (&Data, (VOID *)(UINTN)(Ram + 0x100), sizeof (Data));
  if (EFI_ERROR (Status) || (Exit.InstructionCount != 1) || (Cpu.Pc != 0x44) || (Data != Cpu.X[3])) {
    goto Finish;
  }

  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Exit.InstructionCount != 1) || (Cpu.Pc != 0x48) || (Cpu.X[5] != Data)) {
    goto Finish;
  }

  Cpu.Pc = 0x40;
  Cpu.X[4] = EFI_PAGE_SIZE - 4;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Exit.Reason != Arm64TcgExitMemoryFault) ||
      (Exit.Far != EFI_PAGE_SIZE - 4) || (Cpu.Pc != 0x40)) {
    goto Finish;
  }

  for (Index = 0; Index < sizeof (Stores) / sizeof (Stores[0]); ++Index) {
    mRuntimeFailureStage = 0x100 + Index;
    Services->SetMem ((VOID *)(UINTN)(Ram + 0x100), 16, 0xA5);
    Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), (VOID *)&Stores[Index], sizeof (UINT32));
    Cpu.Pc = 0x40;
    Cpu.X[3] = 0xFEDCBA9876543210ULL;
    Cpu.X[4] = 0x100;
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (Status) || (Exit.InstructionCount != 1) || (Cpu.Pc != 0x44)) {
      goto Finish;
    }

    for (Register = 0; Register < 16; ++Register) {
      UINT8 Expected;
      Expected = Register < ((UINTN)1 << Index) ? (UINT8)(Cpu.X[3] >> (Register * 8)) : 0xA5;
      if (((UINT8 *)(UINTN)(Ram + 0x100))[Register] != Expected) {
        goto Finish;
      }
    }
  }

  Data = 0x88776655800080FFULL;
  Services->CopyMem ((VOID *)(UINTN)(Ram + 0x100), &Data, sizeof (Data));
  for (Index = 0; Index < sizeof (Loads) / sizeof (Loads[0]); ++Index) {
    mRuntimeFailureStage = 0x200 + Index;
    Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), (VOID *)&Loads[Index], sizeof (UINT32));
    Cpu.Pc = 0x40;
    Cpu.X[5] = MAX_UINT64;
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (Status) || (Exit.InstructionCount != 1) ||
        (Cpu.Pc != 0x44) || (Cpu.X[5] != LoadExpected[Index])) {
      goto Finish;
    }
  }

  mRuntimeFailureStage = 0x300;
  Replacement = 0x94000003; // BL +12
  Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), &Replacement, sizeof (Replacement));
  Cpu.Pc = 0x40;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Cpu.Pc != 0x4C) || (Cpu.X[30] != 0x44)) {
    goto Finish;
  }

  Replacement = 0xD61F00A0; // BR X5
  Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), &Replacement, sizeof (Replacement));
  Cpu.Pc = 0x40;
  Cpu.X[5] = 0x80;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Cpu.Pc != 0x80)) {
    goto Finish;
  }

  Replacement = 0xD63F03C0; // BLR X30 reads the old link register
  Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), &Replacement, sizeof (Replacement));
  Cpu.Pc = 0x40;
  Cpu.X[30] = 0x90;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Cpu.Pc != 0x90) || (Cpu.X[30] != 0x44)) {
    goto Finish;
  }

  Replacement = 0xD65F03C0; // RET X30
  Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), &Replacement, sizeof (Replacement));
  Cpu.Pc = 0x40;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
  if (EFI_ERROR (Status) || (Cpu.Pc != 0x44)) {
    goto Finish;
  }

  for (Index = 0; Index < sizeof (CompareBranches) / sizeof (CompareBranches[0]); ++Index) {
    mRuntimeFailureStage = 0x310 + Index;
    Services->CopyMem ((VOID *)(UINTN)(Ram + 0x40), (VOID *)&CompareBranches[Index], sizeof (UINT32));
    Cpu.Pc = 0x40;
    Cpu.X[5] = CompareValues[Index];
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (Status) || (Cpu.Pc != 0x48)) {
      goto Finish;
    }

    Cpu.Pc = 0x40;
    Cpu.X[5] = CompareNotTaken[Index];
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (Status) || (Cpu.Pc != 0x44)) {
      goto Finish;
    }
  }

  Cpu.Pc = EFI_PAGE_SIZE;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (Status) || (Exit.Reason != Arm64TcgExitMemoryFault) ||
      (Exit.Far != EFI_PAGE_SIZE) || (Cpu.Pc != EFI_PAGE_SIZE)) {
    goto Finish;
  }

  Cpu.Pc = 1;
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (Status) || (Exit.Reason != Arm64TcgExitMemoryFault) || (Exit.Far != 1)) {
    goto Finish;
  }

  // Compare generated EFI code against independently executed QEMU TCG cases.
  for (Index = 0; Index < sizeof (mReferenceCases) / sizeof (mReferenceCases[0]); ++Index) {
    Services->CopyMem ((VOID *)(UINTN)Ram, (VOID *)mReferenceCases[Index].Instructions,
                       sizeof (mReferenceCases[Index].Instructions));
    Services->SetMem (&Cpu, sizeof (Cpu), 0);
    Services->CopyMem (Cpu.X, (VOID *)mReferenceCases[Index].Initial, sizeof (mReferenceCases[Index].Initial));
    Cpu.Pstate = 0xA0012345;
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 8, &Exit);
    if (EFI_ERROR (Status) || (Exit.InstructionCount != 8) || (Cpu.Pc != 32) ||
        ((Cpu.Pstate & (0xFULL << 28)) != mReferenceCases[Index].ExpectedNzcv) ||
        ((Cpu.Pstate & ~(0xFULL << 28)) != 0x12345)) {
      goto Finish;
    }

    for (Register = 0; Register < 4; ++Register) {
      if (Cpu.X[Register] != mReferenceCases[Index].Expected[Register]) {
        goto Finish;
      }
    }
  }

  for (Flags = 0; Flags < 16; ++Flags) {
    for (Condition = 0; Condition < 16; ++Condition) {
      Replacement = 0x54000040 | (UINT32)Condition; // B.cond +8
      Services->CopyMem ((VOID *)(UINTN)Ram, &Replacement, sizeof (Replacement));
      Services->SetMem (&Cpu, sizeof (Cpu), 0);
      Cpu.Pstate = ((UINT64)Flags << 28) | 0x12345;
      Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
      if (EFI_ERROR (Status) || (Exit.InstructionCount != 1) ||
          (Cpu.Pc != (mBranchTaken[Flags][Condition] ? 8 : 4)) ||
          (Cpu.Pstate != (((UINT64)Flags << 28) | 0x12345))) {
        goto Finish;
      }
    }
  }

#ifdef OC_ARM64_QEMU_TCG
  {
    ARM64_TCG_STATS Before, After;
    Cpu.Pc = 0;
    Replacement = 0xd28000e0; // MOVZ X0, #7
    Services->CopyMem ((VOID *)(UINTN)Ram, &Replacement, sizeof (Replacement));
    if (EFI_ERROR (Arm64TcgRuntimeGetStats (Runtime, &Before))) goto Finish;
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (Status)) goto Finish;
    Cpu.Pc = 0;
    Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
    if (EFI_ERROR (Status) || EFI_ERROR (Arm64TcgRuntimeGetStats (Runtime, &After)) ||
        After.CacheHits <= Before.CacheHits || After.Translations > Before.Translations + 1)
      goto Finish;
  }
  // PC-relative instructions use the guest PC, including negative offsets.
  Replacement = 0x10ffffe6; // ADR X6, PC - 4
  Services->CopyMem ((VOID *)(UINTN)Ram, &Replacement, sizeof (Replacement));
  Services->SetMem (&Cpu, sizeof (Cpu), 0);
  Status = Arm64TcgRuntimeRunBlock (Runtime, &Cpu, 1, &Exit);
  if (EFI_ERROR (Status) || (Cpu.X[6] != MAX_UINT64 - 3) || (Cpu.Pc != 4)) goto Finish;
#endif
  Result = EFI_SUCCESS;

Finish:
  Status = Arm64TcgRuntimeDestroy (&Runtime);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Services->FreePages (Ram, 1);
  return EFI_ERROR (Result) ? Result : Status;
}
