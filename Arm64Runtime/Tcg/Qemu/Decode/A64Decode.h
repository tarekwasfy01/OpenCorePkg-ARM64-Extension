/** @file
  Narrow adapter to the QEMU A64 decoder. Decode results are not executable.
  SPDX-License-Identifier: GPL-2.0-or-later
**/
#ifndef OC_A64_DECODE_H
#define OC_A64_DECODE_H
#include <Uefi.h>

typedef enum {
  OcA64Add, OcA64Adds, OcA64Sub, OcA64Subs, OcA64Movz, OcA64Movk,
  OcA64B, OcA64BCond, OcA64Ldr, OcA64Str, OcA64Bl, OcA64Br,
  OcA64Blr, OcA64Ret, OcA64Nop, OcA64Cb, OcA64Tb, OcA64Adr, OcA64Adrp,
  OcA64AddReg, OcA64AddsReg, OcA64SubReg, OcA64SubsReg, OcA64Ldp, OcA64Stp, OcA64Logic, OcA64Bitfield, OcA64Csel, OcA64Movn, OcA64Madd, OcA64Carry, OcA64Ccmp, OcA64ShiftVar, OcA64Div, OcA64MulHigh, OcA64Ext
} OC_A64_KIND;

STATIC
inline
BOOLEAN
OcA64IsBranch (
  IN OC_A64_KIND Kind
  )
{
  return (Kind == OcA64B) || (Kind == OcA64BCond) || (Kind == OcA64Bl) ||
         (Kind == OcA64Br) || (Kind == OcA64Blr) || (Kind == OcA64Ret) ||
         (Kind == OcA64Cb) || (Kind == OcA64Tb);
}

typedef struct {
  OC_A64_KIND  Kind;
  INT32        Rd;
  INT32        Rn;
  INT32        Immediate;
  // Arithmetic/move: register bits. Memory: QEMU log2(access bytes).
  INT32        Width;
  INT32        Auxiliary;
  // QEMU load/store fields, or the HBC bit for conditional branches.
  INT32        Sign;
  INT32        Writeback;
  INT32        PostIndex;
  INT32        Unprivileged;
  INT32        Extend;
  INT32        BranchConsistent;
  INT32        Bit;
  INT32        Rm, ShiftType, ShiftAmount;
  INT32        Rt2, PairDelta, LogicOp, Invert;
  INT32        RegOffset, OffsetOption, OffsetShift;
  INT32        LogicImmediate;
  UINT64       Mask;
} OC_A64_DECODED;

/**
  Decode only the currently mapped QEMU patterns. No CPU features are checked.
  Immediate and memory fields retain QEMU's decoded units and conventions.
  Auxiliary holds the move-wide shift selector or branch condition.
  Decoded is unchanged on failure.
**/
EFI_STATUS
EFIAPI
OcA64Decode (
  IN UINT32            Instruction,
  OUT OC_A64_DECODED   *Decoded
  );
#endif
