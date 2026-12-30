/** @file
  Execute QEMU-emitter-generated scalar code in X64 EFI.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "../X64JitCodePages.h"
#include "../Qemu/Emitter/ScalarEmitter.h"

typedef UINT64 (EFIAPI *SCALAR_FUNCTION)(UINT64 Value);
typedef VOID (EFIAPI *BLOCK_FUNCTION)(ARM64_TCG_CPU_STATE *Cpu);

typedef struct {
  UINT32  Instruction;
  UINT64  Input;
  UINT64  Expected;
} SCALAR_CASE;

EFI_STATUS
EFIAPI
Arm64TcgTestScalarEmitter (
  IN OUT ARM64_X64_JIT_CODE_PAGES  *Code
  )
{
  STATIC CONST SCALAR_CASE Cases[] = {
    { 0x91000442, 0xFFFFFFFFFFFFFFFFULL, 0 },
    { 0xD1000442, 0, 0xFFFFFFFFFFFFFFFFULL },
    { 0x11000442, 0x12345678FFFFFFFFULL, 0 },
    { 0x91400442, 7, 0x1007 },
    { 0x91000042, 0x123456789ABCDEF0ULL, 0x123456789ABCDEF0ULL }
  };
  UINTN       Index;
  UINTN       Written;
  UINT8       *Buffer;
  EFI_STATUS  Status;
  ARM64_TCG_CPU_STATE Cpu;
  STATIC CONST UINT32 Block[] = {
    0xD2800020, // MOVZ X0, #1
    0xF2A24680, // MOVK X0, #0x1234, LSL #16
    0x91000442, // ADD X2, X2, #1
    0xD10007FF, // SUB SP, SP, #1
    0x11000463, // ADD W3, W3, #1
    0xD280003F  // MOVZ XZR, #1
  };

  Buffer = (UINT8 *)(UINTN)Code->Base;
  for (Index = 0; Index < (sizeof (Cases) / sizeof (Cases[0])); ++Index) {
    Status = Arm64X64JitCodePagesMakeWritable (Code);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    Status = OcQemuEmitScalar (Cases[Index].Instruction, Buffer, EFI_PAGE_SIZE, &Written);
    if (EFI_ERROR (Status) || (Written == 0) || (Written > OC_QEMU_SCALAR_MIN_CAPACITY)) {
      return EFI_DEVICE_ERROR;
    }

    Status = Arm64X64JitCodePagesMakeExecutable (Code);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (((SCALAR_FUNCTION)(UINTN)Buffer) (Cases[Index].Input) != Cases[Index].Expected) {
      return EFI_DEVICE_ERROR;
    }
  }

  Status = Arm64X64JitCodePagesMakeWritable (Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if ((OcQemuEmitScalar (0xB1000442, Buffer, EFI_PAGE_SIZE, &Written) != EFI_UNSUPPORTED) ||
      (Written != 0) ||
      (OcQemuEmitScalar (0x91000442, Buffer, 1, &Written) != EFI_BUFFER_TOO_SMALL) ||
      (Written != 0)) {
    return EFI_DEVICE_ERROR;
  }

  Status = OcQemuEmitStraightBlock (Block, sizeof (Block) / sizeof (Block[0]),
                                    Buffer, EFI_PAGE_SIZE, &Written);
  if (EFI_ERROR (Status) || (Written == 0)) {
    return EFI_DEVICE_ERROR;
  }

  Status = Arm64X64JitCodePagesMakeExecutable (Code);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Cpu.X[0] = 0;
  Cpu.X[2] = MAX_UINT64;
  Cpu.X[3] = 0x12345678FFFFFFFFULL;
  Cpu.Sp = 0x1000;
  Cpu.Pc = 0x40080000;
  Cpu.Pstate = 0xA0000000;
  ((BLOCK_FUNCTION)(UINTN)Buffer) (&Cpu);
  if ((Cpu.X[0] != 0x12340001) || (Cpu.X[2] != 0) || (Cpu.X[3] != 0) ||
      (Cpu.Sp != 0xFFF) || (Cpu.Pc != 0x40080018) || (Cpu.Pstate != 0xA0000000)) {
    return EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}
