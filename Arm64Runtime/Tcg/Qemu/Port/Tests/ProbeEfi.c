/** @file
  Compare QEMU TCG IR generated in EFI against standalone QEMU A64 results.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include <Uefi.h>
#include <stdint.h>
#include <stddef.h>
#include "../../../X64JitCodePages.h"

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

  MeasureFixture (SystemTable);
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"PASS QEMU A64 TCG IR x64 EFI execution\r\n");
  Arm64X64JitCodePagesFree (SystemTable->BootServices, &Code);
  return EFI_SUCCESS;

Failed:
  SystemTable->ConOut->OutputString (SystemTable->ConOut, L"FAIL QEMU TCG IR x64 EFI execution\r\n");
  if (Code.PageCount != 0) {
    Arm64X64JitCodePagesFree (SystemTable->BootServices, &Code);
  }

  return EFI_DEVICE_ERROR;
}
