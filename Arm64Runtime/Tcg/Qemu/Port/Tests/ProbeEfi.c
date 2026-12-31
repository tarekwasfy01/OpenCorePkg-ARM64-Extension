/** @file
  Compare QEMU TCG IR generated in EFI against standalone QEMU A64 results.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include <Uefi.h>
#include <stdint.h>
#include <stddef.h>
#include "../../../X64JitCodePages.h"
#include "../Runtime/ProbeState.h"
#include "../../../../Loader/Arm64PeImage.h"
#include "ProbeEntryFixture.h"

typedef struct {
  UINT64 Initial[4];
  UINT32 Instructions[8];
  UINT64 Expected[4];
  UINT64 ExpectedNzcv;
} QEMU_REFERENCE_CASE;

#include "../../../Tests/QemuReference.inc"

extern int OcTcgProbePrepare (void *Buffer, size_t Size, const unsigned *Words,
                              size_t Count, unsigned Index);
extern uintptr_t OcTcgProbeExecute (void *State, unsigned Index);

// These are virtual TSC ticks when the fixture runs under QEMU.
STATIC UINT64
ReadTsc (VOID)
{
  UINT32 Low;
  UINT32 High;
  __asm__ volatile ("lfence; rdtsc; lfence" : "=a" (Low), "=d" (High) :: "memory");
  return ((UINT64)High << 32) | Low;
}

// Equivalent straight-line x64 C baseline for the six-instruction fixture.
STATIC __attribute__((noinline)) VOID
NativeFixture (volatile UINT64 *State)
{
  State[0] = 35;
  State[1] = State[0] + 7;
  State[2] = State[1] - 2;
  State[3] = 4;
  State[3] = (State[3] & ~0xFFFF0000ULL) | 0x12340000ULL;
  State[30] = State[32] + 24;
  State[32] += 28;
}

STATIC VOID
PrintTicks (EFI_SYSTEM_TABLE *Table, CONST CHAR16 *Label, UINT64 Value)
{
  CHAR16 Digits[22];
  UINTN  Position;
  Position = ARRAY_SIZE (Digits) - 1;
  Digits[Position] = 0;
  do {
    Digits[--Position] = (CHAR16)(L'0' + Value % 10);
    Value /= 10;
  } while (Value != 0);
  Table->ConOut->OutputString (Table->ConOut, (CHAR16 *)Label);
  Table->ConOut->OutputString (Table->ConOut, &Digits[Position]);
  Table->ConOut->OutputString (Table->ConOut, L"\r\n");
}

STATIC VOID
SortTicks (UINT64 *Values, UINTN Count)
{
  UINTN I;
  UINTN J;
  for (I = 1; I < Count; I++) {
    UINT64 V = Values[I];
    J = I;
    while ((J != 0) && (Values[J - 1] > V)) {
      Values[J] = Values[J - 1];
      J--;
    }
    Values[J] = V;
  }
}

STATIC VOID
MeasureFixture (EFI_SYSTEM_TABLE *Table)
{
  UINT64 State[34];
  UINT64 Tcg[5];
  UINT64 Native[5];
  UINT64 Start;
  UINTN  Trial;
  UINTN  Iteration;

  for (Trial = 0; Trial < ARRAY_SIZE (Tcg); Trial++) {
    Table->BootServices->SetMem (State, sizeof (State), 0);
    Start = ReadTsc ();
    for (Iteration = 0; Iteration < 10000; Iteration++) {
      OcTcgProbeExecute (State, 0);
    }
    Tcg[Trial] = ReadTsc () - Start;
    Table->BootServices->SetMem (State, sizeof (State), 0);
    Start = ReadTsc ();
    for (Iteration = 0; Iteration < 10000; Iteration++) {
      NativeFixture (State);
    }
    Native[Trial] = ReadTsc () - Start;
  }

  SortTicks (Tcg, ARRAY_SIZE (Tcg));
  SortTicks (Native, ARRAY_SIZE (Native));
  PrintTicks (Table, L"BENCH 10000 blocks TCG TSC ticks min ", Tcg[0]);
  PrintTicks (Table, L"BENCH 10000 blocks TCG TSC ticks median ", Tcg[2]);
  PrintTicks (Table, L"BENCH 10000 blocks TCG TSC ticks max ", Tcg[4]);
  PrintTicks (Table, L"BENCH 10000 blocks x64 C TSC ticks min ", Native[0]);
  PrintTicks (Table, L"BENCH 10000 blocks x64 C TSC ticks median ", Native[2]);
  PrintTicks (Table, L"BENCH 10000 blocks x64 C TSC ticks max ", Native[4]);
}

EFI_STATUS
EFIAPI
EfiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  ARM64_X64_JIT_CODE_PAGES  Code = { 0 };
  UINT64                   State[34] = { 0 };
  CONST unsigned           Words[] = {
    0xD2800460, // MOVZ X0, #35
    0x91001C01, // ADD X1, X0, #7
    0xD1000822, // SUB X2, X1, #2
    0x52800083, // MOVZ W3, #4
    0xF2A24683, // MOVK X3, #0x1234, LSL #16
    0x94000002  // BL +8
  };
  CONST unsigned           Unsupported[] = { 0xD4400000 };
  CONST unsigned           MemoryWords[] = {
    0xF9000401, // STR X1, [X0, #8]
    0xF9400402, // LDR X2, [X0, #8]
    0x39000403, // STRB W3, [X0, #1]
    0x39800404, // LDRSB X4, [X0, #1]
    0x39C00405, // LDRSB W5, [X0, #1]
    0xB90003FF  // STR WZR, [SP]
  };
  CONST unsigned           FaultWords[] = {
    0x39000403, // STRB W3, [X0, #1]
    0xF9400402  // LDR X2, [X0, #8]
  };
  OcProbeState             MemoryState;
  UINT8                    Ram[32];
  UINTN                    MemoryIndex;
  UINTN                    BranchIndex;
  UINTN                    Flags;
  OcPeImage                Image;
  VOID                     *GuestImage = NULL;
  UINTN                    PeIndex;
  UINT64                   GuestBase = 0x100000;
  CONST unsigned           OtherBranches[] = {
    0x34000040, // CBZ W0, +8
    0xB5000040, // CBNZ X0, +8
    0xB6F80040, // TBZ X0, #63, +8
    0xB7F80040, // TBNZ X0, #63, +8
    0xD63F03C0, // BLR X30
    0xD65F03C0, // RET X30
    0xD61F0020  // BR X1
  };
  EFI_STATUS               Status;
  UINTN                    Index;
  UINTN                    Register;
  UINTN                    Bytes;

  (VOID)ImageHandle;
  Bytes = 256 * EFI_PAGE_SIZE;
  Status = Arm64X64JitCodePagesAllocate (SystemTable->BootServices, &Code, 256);
  if (EFI_ERROR (Status)) {
    goto Failed;
  }

  if ((OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes, Unsupported, 1, 0) >= 0) ||
      (OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes, Words, 6, 0) <= 0))
  {
    goto Failed;
  }

  for (Index = 0; Index < ARRAY_SIZE (mReferenceCases); Index++) {
    if (OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes,
                           mReferenceCases[Index].Instructions, 8, (unsigned)Index + 1) <= 0)
    {
      goto Failed;
    }
  }

  MemoryIndex = ARRAY_SIZE (mReferenceCases) + 1;
  if ((OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes, MemoryWords,
                          ARRAY_SIZE (MemoryWords), (unsigned)MemoryIndex) <= 0) ||
      (OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes, FaultWords,
                          ARRAY_SIZE (FaultWords), (unsigned)MemoryIndex + 1) <= 0))
  {
    goto Failed;
  }

  BranchIndex = MemoryIndex + 2;
  for (Index = 0; Index < 16; Index++) {
    unsigned Word = 0x54000040U | (unsigned)Index;
    if (OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes, &Word, 1,
                           (unsigned)(BranchIndex + Index)) <= 0)
    {
      goto Failed;
    }
  }

  for (Index = 0; Index < ARRAY_SIZE (OtherBranches); Index++) {
    if (OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes, &OtherBranches[Index], 1,
                           (unsigned)(BranchIndex + 16 + Index)) <= 0)
    {
      goto Failed;
    }
  }

  // Load a real ARM64 PE entry into guest memory before translating its code.
  if ((OcPeInspect (mArm64Fixture, sizeof (mArm64Fixture), &Image) != OcPeSuccess) ||
      (OcPeInspect (mArm64Fixture, 63, &Image) != OcPeInvalid))
  {
    goto Failed;
  }
  Status = SystemTable->BootServices->AllocatePool (EfiLoaderData, Image.image_size, &GuestImage);
  if (EFI_ERROR (Status) ||
      (OcPeLoad (mArm64Fixture, sizeof (mArm64Fixture), GuestImage, Image.image_size,
                 GuestBase, &Image) != OcPeSuccess))
  {
    goto Failed;
  }
  PeIndex = BranchIndex + 16 + ARRAY_SIZE (OtherBranches);
  if (OcTcgProbePrepare ((VOID *)(UINTN)Code.Base, Bytes,
                         (const unsigned *)((UINT8 *)GuestImage + Image.entry_rva),
                         9, (unsigned)PeIndex) <= 0)
  {
    goto Failed;
  }

  Status = Arm64X64JitCodePagesMakeExecutable (&Code);
  if (EFI_ERROR (Status)) {
    goto Failed;
  }

  if ((OcTcgProbeExecute (State, 0) != 0) || (State[0] != 35) ||
      (State[1] != 42) || (State[2] != 40) || (State[3] != 0x12340004) ||
      (State[30] != 24) || (State[32] != 28))
  {
    goto Failed;
  }

  for (Index = 0; Index < ARRAY_SIZE (mReferenceCases); Index++) {
    SystemTable->BootServices->SetMem (State, sizeof (State), 0);
    for (Register = 0; Register < 4; Register++) {
      State[Register] = mReferenceCases[Index].Initial[Register];
    }

    State[33] = 0xA0000000;
    if ((OcTcgProbeExecute (State, (unsigned)Index + 1) != 0) || (State[32] != 32) ||
        ((State[33] & 0xF0000000) != mReferenceCases[Index].ExpectedNzcv))
    {
      goto Failed;
    }

    for (Register = 0; Register < 4; Register++) {
      if (State[Register] != mReferenceCases[Index].Expected[Register]) {
        goto Failed;
      }
    }
  }

  SystemTable->BootServices->SetMem (&MemoryState, sizeof (MemoryState), 0);
  SystemTable->BootServices->SetMem (Ram, sizeof (Ram), 0xAA);
  MemoryState.ram = Ram;
  MemoryState.ram_size = sizeof (Ram);
  MemoryState.sp = 16;
  MemoryState.x[1] = 0x8877665544332211ULL;
  MemoryState.x[3] = 0x80;
  if ((OcTcgProbeExecute (&MemoryState, (unsigned)MemoryIndex) != 0) ||
      (MemoryState.fault != 0) || (MemoryState.pc != 24) ||
      (MemoryState.x[2] != 0x8877665544332211ULL) ||
      (MemoryState.x[4] != 0xFFFFFFFFFFFFFF80ULL) ||
      (MemoryState.x[5] != 0xFFFFFF80ULL) ||
      (Ram[1] != 0x80) || (Ram[8] != 0x11) || (Ram[15] != 0x88) ||
      (Ram[16] != 0) || (Ram[19] != 0))
  {
    goto Failed;
  }

  SystemTable->BootServices->SetMem (&MemoryState, sizeof (MemoryState), 0);
  SystemTable->BootServices->SetMem (Ram, sizeof (Ram), 0xAA);
  MemoryState.ram = Ram;
  MemoryState.ram_size = 12;
  MemoryState.pc = 0x1000;
  MemoryState.x[2] = 0x1234;
  MemoryState.x[3] = 0x42;
  if ((OcTcgProbeExecute (&MemoryState, (unsigned)MemoryIndex + 1) != 0) ||
      (MemoryState.fault != 1) || (MemoryState.fault_address != 8) ||
      (MemoryState.pc != 0x1004) || (MemoryState.x[2] != 0x1234) ||
      (Ram[1] != 0x42) || (Ram[8] != 0xAA))
  {
    goto Failed;
  }

  // A null backing and a zero-sized window must both fault before dereferencing.
  MemoryState.ram = NULL;
  MemoryState.ram_size = sizeof (Ram);
  MemoryState.fault = 0;
  if ((OcTcgProbeExecute (&MemoryState, (unsigned)MemoryIndex + 1) != 0) ||
      (MemoryState.fault != 1) || (MemoryState.fault_address != 1))
  {
    goto Failed;
  }

  MemoryState.ram = Ram;
  MemoryState.ram_size = 0;
  MemoryState.fault = 0;
  if ((OcTcgProbeExecute (&MemoryState, (unsigned)MemoryIndex + 1) != 0) ||
      (MemoryState.fault != 1) || (MemoryState.fault_address != 1))
  {
    goto Failed;
  }

  for (Flags = 0; Flags < 16; Flags++) {
    for (Index = 0; Index < 16; Index++) {
      SystemTable->BootServices->SetMem (State, sizeof (State), 0);
      State[32] = 0x1000;
      State[33] = Flags << 28;
      if ((OcTcgProbeExecute (State, (unsigned)(BranchIndex + Index)) != 0) ||
          (State[32] != (mBranchTaken[Flags][Index] ? 0x1008 : 0x1004)))
      {
        goto Failed;
      }
    }
  }

  for (Index = 0; Index < ARRAY_SIZE (OtherBranches); Index++) {
    UINT64 ExpectedPc;
    UINT64 ExpectedLink;
    UINTN  Variant;
    for (Variant = 0; Variant < 2; Variant++) {
      SystemTable->BootServices->SetMem (State, sizeof (State), 0);
      State[0] = Variant ? 0x8000000000000001ULL : 0;
      State[1] = 0x3000;
      State[30] = 0x2000;
      State[32] = 0x1000;
      if (Index == 0) {
        ExpectedPc = Variant ? 0x1004 : 0x1008;
      } else if (Index == 1) {
        ExpectedPc = Variant ? 0x1008 : 0x1004;
      } else if (Index == 2) {
        ExpectedPc = Variant ? 0x1004 : 0x1008;
      } else if (Index == 3) {
        ExpectedPc = Variant ? 0x1008 : 0x1004;
      } else {
        ExpectedPc = Index == 6 ? 0x3000 : 0x2000;
      }

      ExpectedLink = Index == 4 ? 0x1004 : 0x2000;
      if ((OcTcgProbeExecute (State, (unsigned)(BranchIndex + 16 + Index)) != 0) ||
          (State[32] != ExpectedPc) || (State[30] != ExpectedLink))
      {
        goto Failed;
      }
    }
  }

  SystemTable->BootServices->SetMem (&MemoryState, sizeof (MemoryState), 0);
  SystemTable->BootServices->SetMem (Ram, sizeof (Ram), 0);
  MemoryState.ram = Ram;
  MemoryState.ram_size = sizeof (Ram);
  MemoryState.pc = GuestBase + Image.entry_rva;
  MemoryState.x[30] = 0x1234;
  if ((OcTcgProbeExecute (&MemoryState, (unsigned)PeIndex) != 0) ||
      (MemoryState.fault != 0) || (MemoryState.pc != 0x1234) ||
      (MemoryState.x[1] != 42) || (MemoryState.x[2] != 42) ||
      (MemoryState.x[3] != 43) || (Ram[8] != 42) ||
      (MemoryState.x[4] != GuestBase + Image.entry_rva + 16) ||
      (MemoryState.x[5] != ((GuestBase + Image.entry_rva + 20) & ~(UINT64)0xFFF)) ||
      (MemoryState.x[6] != GuestBase + Image.entry_rva + 20) ||
      (MemoryState.x[7] != (((GuestBase + Image.entry_rva + 28) & ~(UINT64)0xFFF) - 4096)))
  {
    goto Failed;
  }
  SystemTable->BootServices->FreePool (GuestImage);
  GuestImage = NULL;
  MeasureFixture (SystemTable);
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS QEMU A64 TCG IR x64 EFI execution\r\n");
  Arm64X64JitCodePagesFree (SystemTable->BootServices, &Code);
  return EFI_SUCCESS;

Failed:
  if (GuestImage != NULL) {
    SystemTable->BootServices->FreePool (GuestImage);
  }
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL QEMU TCG IR x64 EFI execution\r\n");
  if (Code.PageCount != 0) {
    Arm64X64JitCodePagesFree (SystemTable->BootServices, &Code);
  }

  return EFI_DEVICE_ERROR;
}
