/** @file
  Narrow adapter for QEMU's x86 scalar emission primitives.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#ifndef OC_QEMU_SCALAR_EMITTER_H
#define OC_QEMU_SCALAR_EMITTER_H
#include <Uefi.h>
#include "../../Arm64TcgRuntime.h"

#define OC_QEMU_SCALAR_MIN_CAPACITY 64

/**
  Emit an EFI x64 function for one A64 ADD/SUB immediate operation.

  The function accepts the source value as its first EFI argument and returns
  the result. Register selection, flags, PC and SP semantics remain the caller's
  responsibility. Only non-flag-setting ADD/SUB are accepted. Buffer must be
  writable and at least OC_QEMU_SCALAR_MIN_CAPACITY bytes.
**/
EFI_STATUS
EFIAPI
OcQemuEmitScalar (
  IN UINT32    Instruction,
  OUT UINT8   *Buffer,
  IN UINTN     Capacity,
  OUT UINTN   *Written
  );

#define OC_QEMU_STRAIGHT_MAX_INSTRUCTIONS 16

/**
  Emit a straight-line block over ARM64_TCG_CPU_STATE. Supports non-flag-setting
  ADD/SUB immediate with or without flags, MOVZ/MOVK and a terminal B. The generated EFI function
  takes a CPU state pointer, updates registers and PC, and returns. Memory
  operations and conditional branches are unsupported. The caller must
  provide writable code pages.
**/
EFI_STATUS
EFIAPI
OcQemuEmitStraightBlock (
  IN  CONST UINT32  *Instructions,
  IN  UINTN          Count,
  OUT UINT8         *Buffer,
  IN  UINTN          Capacity,
  OUT UINTN         *Written
  );

/**
  Emit a single LDR/STR using a caller-validated host RAM span.
  The generated function takes the CPU state and the resolved span as its
  first and second EFI arguments. The span must remain valid during execution.
**/
EFI_STATUS
EFIAPI
OcQemuEmitMemory (
  IN  UINT32    Instruction,
  OUT UINT8    *Buffer,
  IN  UINTN     Capacity,
  OUT UINTN    *Written
  );
#endif
