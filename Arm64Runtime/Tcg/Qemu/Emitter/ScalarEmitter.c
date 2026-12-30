/** @file
  EFI substrate for a limited set of QEMU x86 emitter primitives.

  This is a scalar emission experiment, not the QEMU TCG IR pipeline. The
  caller owns executable page transitions and architectural state.

  SPDX-License-Identifier: GPL-2.0-or-later
**/
#include "ScalarEmitter.h"
#include "../Decode/A64Decode.h"

typedef UINT32 uint32_t;
typedef UINT8 uint8_t;
typedef INT8 int8_t;
typedef INT32 int32_t;
typedef UINT64 uint64_t;
typedef INT64 tcg_target_long;
typedef INTN intptr_t;
typedef UINTN uintptr_t;
typedef INT32 TCGReg;
enum { TCG_REG_NONE = -1, TCG_REG_ESP = 4, TCG_REG_EBP = 5 };
typedef enum { TCG_TYPE_I32, TCG_TYPE_I64 } TCGType;
typedef struct {
  UINT8    *code_ptr;
  BOOLEAN  carry_live;
} TCGContext;

// The wrapper reserves sufficient space for the complete fixed-size sequence
// before invoking these QEMU-compatible output primitives.
static inline void tcg_out8(TCGContext *s, UINT8 v)
{
  *s->code_ptr++ = v;
}

static inline void tcg_out32(TCGContext *s, UINT32 v)
{
  for (UINTN i = 0; i < 4; ++i) {
    tcg_out8(s, (UINT8)(v >> (i * 8)));
  }
}

static inline void tcg_out64(TCGContext *s, UINT64 v)
{
  for (UINTN i = 0; i < 8; ++i) {
    tcg_out8(s, (UINT8)(v >> (i * 8)));
  }
}

static inline INT64 tcg_pcrel_diff(TCGContext *s, const void *target)
{
  return (INT64)((UINTN)target - (UINTN)s->code_ptr);
}

#define tcg_debug_assert(Expression) ((void)0)
#define g_assert_not_reached() __builtin_trap()
#include "x64-scalar.c.inc"

EFI_STATUS
EFIAPI
OcQemuEmitScalar (
  IN UINT32    Instruction,
  OUT UINT8   *Buffer,
  IN UINTN     Capacity,
  OUT UINTN   *Written
  )
{
  OC_A64_DECODED  Decoded;
  TCGContext      Context;
  EFI_STATUS      Status;
  INT32           RexW;

  if (Written == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *Written = 0;
  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (Capacity < OC_QEMU_SCALAR_MIN_CAPACITY) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Status = OcA64Decode (Instruction, &Decoded);
  if (EFI_ERROR (Status) || ((Decoded.Kind != OcA64Add) && (Decoded.Kind != OcA64Sub))) {
    return EFI_UNSUPPORTED;
  }

  Context.code_ptr = Buffer;
  Context.carry_live = FALSE;
  RexW = (Decoded.Width == 64) ? P_REXW : 0;

  // EFI x64 ABI passes the source in RCX and returns the result in RAX.
  // Emit MOV RAX, RCX; load the immediate into RDX; then use QEMU's
  // register arithmetic emitter. The 32-bit form zero-extends RAX.
  tcg_out_modrm (&Context, OPC_MOVL_GvEv | RexW, 0, 1);
  tcg_out_movi_int (&Context, TCG_TYPE_I64, 2, (UINT32)Decoded.Immediate);
  tgen_arithr (&Context, (Decoded.Kind == OcA64Add ? ARITH_ADD : ARITH_SUB) | RexW, 0, 2);
  tcg_out_opc (&Context, OPC_RET, 0, 0, 0);
  *Written = (UINTN)(Context.code_ptr - Buffer);
  return EFI_SUCCESS;
}

STATIC
VOID
EmitConstant (
  IN TCGContext  *Context,
  IN TCGReg       Register,
  IN UINT64       Value
  )
{
  // Use QEMU's compact immediate form when it is position independent.
  if (Value <= MAX_UINT32) {
    tcg_out_movi_int (Context, TCG_TYPE_I64, Register, (INT64)Value);
  } else {
    tcg_out_opc (Context, OPC_MOVL_Iv + P_REXW + LOWREGMASK (Register), 0, Register, 0);
    tcg_out64 (Context, Value);
  }
}

STATIC
INTN
RegisterOffset (
  IN INT32 Register
  )
{
  return Register == 31
         ? OFFSET_OF (ARM64_TCG_CPU_STATE, Sp)
         : OFFSET_OF (ARM64_TCG_CPU_STATE, X) + Register * sizeof (UINT64);
}

STATIC
VOID
EmitStateLoad (
  IN TCGContext  *Context,
  IN INTN         Offset,
  IN BOOLEAN      Wide
  )
{
  tcg_out_modrm_offset (Context, OPC_MOVL_GvEv | (Wide ? P_REXW : 0), 0, 1, Offset);
}

STATIC
VOID
EmitStateStore (
  IN TCGContext  *Context,
  IN INTN         Offset
  )
{
  tcg_out_modrm_offset (Context, OPC_MOVL_EvGv | P_REXW, 0, 1, Offset);
}

STATIC
VOID
EmitPcDelta (
  IN TCGContext  *Context,
  IN INT64        Delta
  )
{
  EmitStateLoad (Context, OFFSET_OF (ARM64_TCG_CPU_STATE, Pc), TRUE);
  EmitConstant (Context, 2, (UINT64)Delta);
  tgen_arithr (Context, ARITH_ADD | P_REXW, 0, 2);
  EmitStateStore (Context, OFFSET_OF (ARM64_TCG_CPU_STATE, Pc));
  tcg_out_opc (Context, OPC_RET, 0, 0, 0);
}

STATIC
VOID
EmitNzcv (
  IN TCGContext  *Context,
  IN BOOLEAN     Subtract
  )
{
  STATIC CONST INT32 Conditions[] = { JCC_JS, JCC_JE, 0, JCC_JO };
  UINTN              Index;
  INT32              Condition;

  // Capture host flags before any arithmetic used to assemble PSTATE.
  for (Index = 0; Index < 4; ++Index) {
    Condition = Index == 2 ? (Subtract ? JCC_JAE : JCC_JB) : Conditions[Index];
    tcg_out_modrm (Context, OPC_SETCC | Condition, 0, 8 + (INT32)Index);
  }

  for (Index = 0; Index < 4; ++Index) {
    tcg_out_ext8u (Context, 8 + (INT32)Index, 8 + (INT32)Index);
    tcg_out_shifti (Context, SHIFT_SHL, 8 + (INT32)Index, 31 - (INT32)Index);
  }

  EmitStateLoad (Context, OFFSET_OF (ARM64_TCG_CPU_STATE, Pstate), TRUE);
  EmitConstant (Context, 2, ~(0xFULL << 28));
  tgen_arithr (Context, ARITH_AND | P_REXW, 0, 2);
  for (Index = 0; Index < 4; ++Index) {
    tgen_arithr (Context, ARITH_OR | P_REXW, 0, 8 + (INT32)Index);
  }

  EmitStateStore (Context, OFFSET_OF (ARM64_TCG_CPU_STATE, Pstate));
}

STATIC
VOID
EmitFlagBit (
  IN TCGContext  *Context,
  IN TCGReg       Register,
  IN INT32        Bit
  )
{
  tcg_out_modrm_offset (Context, OPC_MOVL_GvEv, Register, 1, OFFSET_OF (ARM64_TCG_CPU_STATE, Pstate));
  tcg_out_shifti (Context, SHIFT_SHR, Register, Bit);
  EmitConstant (Context, 2, 1);
  tgen_arithr (Context, ARITH_AND, Register, 2);
}

STATIC
VOID
InvertBit (
  IN TCGContext  *Context,
  IN TCGReg       Register
  )
{
  EmitConstant (Context, 2, 1);
  tgen_arithr (Context, ARITH_XOR, Register, 2);
}

STATIC
VOID
EmitCondition (
  IN TCGContext  *Context,
  IN INT32        Condition
  )
{
  // Match A64 condition pairs using the architectural NZCV bits.
  switch (Condition >> 1) {
    case 0: EmitFlagBit (Context, 8, 30); break; // EQ / NE
    case 1: EmitFlagBit (Context, 8, 29); break; // CS / CC
    case 2: EmitFlagBit (Context, 8, 31); break; // MI / PL
    case 3: EmitFlagBit (Context, 8, 28); break; // VS / VC
    case 4:                                    // HI / LS
      EmitFlagBit (Context, 8, 29);
      EmitFlagBit (Context, 9, 30);
      InvertBit (Context, 9);
      tgen_arithr (Context, ARITH_AND, 8, 9);
      break;
    case 5:                                    // GE / LT
      EmitFlagBit (Context, 8, 31);
      EmitFlagBit (Context, 9, 28);
      tgen_arithr (Context, ARITH_XOR, 8, 9);
      InvertBit (Context, 8);
      break;
    case 6:                                    // GT / LE
      EmitFlagBit (Context, 8, 31);
      EmitFlagBit (Context, 9, 28);
      tgen_arithr (Context, ARITH_XOR, 8, 9);
      InvertBit (Context, 8);
      EmitFlagBit (Context, 9, 30);
      InvertBit (Context, 9);
      tgen_arithr (Context, ARITH_AND, 8, 9);
      break;
    default:                                   // AL / NV are both always
      EmitConstant (Context, 8, 1);
      return;
  }

  if ((Condition & 1) != 0) {
    InvertBit (Context, 8);
  }
}

STATIC
VOID
EmitSelectPc (
  IN TCGContext  *Context,
  IN INT32        MoveCondition,
  IN INT64        Fallthrough,
  IN INT64        Taken
  )
{
  EmitConstant (Context, 0, (UINT64)Fallthrough);
  EmitConstant (Context, 2, (UINT64)Taken);
  // Compare after loading constants, since their emission may change flags.
  tgen_arithr (Context, ARITH_AND | P_REXW, 8, 8);
  tcg_out_modrm (Context, OPC_CMOVCC | MoveCondition | P_REXW, 0, 2);
  tcg_out_modrm_offset (Context, OPC_MOVL_GvEv | P_REXW, 2, 1, OFFSET_OF (ARM64_TCG_CPU_STATE, Pc));
  tgen_arithr (Context, ARITH_ADD | P_REXW, 0, 2);
  EmitStateStore (Context, OFFSET_OF (ARM64_TCG_CPU_STATE, Pc));
  tcg_out_opc (Context, OPC_RET, 0, 0, 0);
}

STATIC
VOID
EmitCompareBranchPc (
  IN TCGContext      *Context,
  IN OC_A64_DECODED  *D,
  IN UINTN            Count
  )
{
  if (D->Rn == 31) {
    EmitConstant (Context, 8, 0);
  } else {
    tcg_out_modrm_offset (Context,
                          OPC_MOVL_GvEv | ((D->Kind == OcA64Tb || D->Width == 64) ? P_REXW : 0),
                          8, 1, RegisterOffset (D->Rn));
  }

  if (D->Kind == OcA64Tb) {
    tcg_out_shifti (Context, SHIFT_SHR | P_REXW, 8, D->Bit);
    EmitConstant (Context, 2, 1);
    tgen_arithr (Context, ARITH_AND, 8, 2);
  }

  EmitSelectPc (Context, D->Auxiliary ? JCC_JNE : JCC_JE,
                (INT64)(Count * 4), (INT64)((Count - 1) * 4) + D->Immediate);
}

STATIC
VOID
EmitLink (
  IN TCGContext  *Context,
  IN UINTN        Count
  )
{
  EmitStateLoad (Context, OFFSET_OF (ARM64_TCG_CPU_STATE, Pc), TRUE);
  EmitConstant (Context, 2, Count * 4);
  tgen_arithr (Context, ARITH_ADD | P_REXW, 0, 2);
  EmitStateStore (Context, RegisterOffset (30));
}

STATIC
VOID
EmitIndirectPc (
  IN TCGContext  *Context,
  IN INT32        Register,
  IN BOOLEAN      Link,
  IN UINTN        Count
  )
{
  // Capture the target before BLR updates X30.
  if (Register == 31) {
    EmitConstant (Context, 8, 0);
  } else {
    tcg_out_modrm_offset (Context, OPC_MOVL_GvEv | P_REXW, 8, 1, RegisterOffset (Register));
  }

  if (Link) {
    EmitLink (Context, Count);
  }

  tcg_out_modrm (Context, OPC_MOVL_GvEv | P_REXW, 0, 8);
  EmitStateStore (Context, OFFSET_OF (ARM64_TCG_CPU_STATE, Pc));
  tcg_out_opc (Context, OPC_RET, 0, 0, 0);
}

EFI_STATUS
EFIAPI
OcQemuEmitStraightBlock (
  IN  CONST UINT32  *Instructions,
  IN  UINTN          Count,
  OUT UINT8         *Buffer,
  IN  UINTN          Capacity,
  OUT UINTN         *Written
  )
{
  OC_A64_DECODED  Decoded[OC_QEMU_STRAIGHT_MAX_INSTRUCTIONS];
  TCGContext      Context;
  EFI_STATUS      Status;
  UINTN           Index;
  UINT64          Shift;
  UINT64          Mask;
  UINT64          Value;
  INT64           PcDelta;
  INT32           RexW;

  if (Written == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *Written = 0;
  if ((Instructions == NULL) || (Buffer == NULL) ||
      (Count == 0) || (Count > OC_QEMU_STRAIGHT_MAX_INSTRUCTIONS)) {
    return EFI_INVALID_PARAMETER;
  }

  // Reserve for the largest flag-setting sequence and the final PC update.
  if (Capacity < Count * 160 + 32) {
    return EFI_BUFFER_TOO_SMALL;
  }

  // Validate the entire block before writing any host code.
  for (Index = 0; Index < Count; ++Index) {
    Status = OcA64Decode (Instructions[Index], &Decoded[Index]);
    if (EFI_ERROR (Status) ||
        ((Decoded[Index].Kind != OcA64Add) && (Decoded[Index].Kind != OcA64Sub) &&
         (Decoded[Index].Kind != OcA64Adds) && (Decoded[Index].Kind != OcA64Subs) &&
         (Decoded[Index].Kind != OcA64Movz) && (Decoded[Index].Kind != OcA64Movk) &&
         (Decoded[Index].Kind != OcA64Nop) && !OcA64IsBranch (Decoded[Index].Kind)) ||
        (OcA64IsBranch (Decoded[Index].Kind) && (Index != Count - 1)) ||
        ((Decoded[Index].Kind == OcA64BCond) && (Decoded[Index].BranchConsistent != 0)) ||
        (((Decoded[Index].Kind == OcA64Movz) || (Decoded[Index].Kind == OcA64Movk)) &&
         ((Decoded[Index].Auxiliary < 0) || (Decoded[Index].Auxiliary > 3) ||
          ((Decoded[Index].Width == 32) && (Decoded[Index].Auxiliary > 1))))) {
      return EFI_UNSUPPORTED;
    }
  }

  Context.code_ptr = Buffer;
  Context.carry_live = FALSE;
  for (Index = 0; Index < Count; ++Index) {
    OC_A64_DECODED *D = &Decoded[Index];
    if (OcA64IsBranch (D->Kind)) {
      break;
    }

    if (D->Kind == OcA64Nop) {
      continue;
    }

    RexW = D->Width == 64 ? P_REXW : 0;
    if ((D->Kind == OcA64Add) || (D->Kind == OcA64Sub) ||
        (D->Kind == OcA64Adds) || (D->Kind == OcA64Subs)) {
      // ADD/SUB immediate use SP for register 31.
      EmitStateLoad (&Context, RegisterOffset (D->Rn), D->Width == 64);
      EmitConstant (&Context, 2, (UINT32)D->Immediate);
      tgen_arithr (&Context, ((D->Kind == OcA64Add || D->Kind == OcA64Adds) ? ARITH_ADD : ARITH_SUB) | RexW, 0, 2);
      if ((D->Kind == OcA64Adds) || (D->Kind == OcA64Subs)) {
        // Flag-setting forms use XZR, rather than SP, for destination 31.
        if (D->Rd != 31) {
          EmitStateStore (&Context, RegisterOffset (D->Rd));
        }

        EmitNzcv (&Context, D->Kind == OcA64Subs);
        continue;
      }
    } else {
      // Move-wide uses XZR/WZR for register 31.
      if (D->Rd == 31) {
        continue;
      }

      Shift = (UINT64)D->Auxiliary * 16;
      Value = (UINT64)(UINT32)D->Immediate << Shift;
      if (D->Kind == OcA64Movz) {
        EmitConstant (&Context, 0, Value);
      } else {
        EmitStateLoad (&Context, RegisterOffset (D->Rd), D->Width == 64);
        Mask = ~(0xFFFFULL << Shift);
        EmitConstant (&Context, 2, Mask);
        tgen_arithr (&Context, ARITH_AND | RexW, 0, 2);
        EmitConstant (&Context, 2, Value);
        tgen_arithr (&Context, ARITH_OR | RexW, 0, 2);
      }
    }

    // A 32-bit host operation zero-extends its result before this 64-bit store.
    EmitStateStore (&Context, RegisterOffset (D->Rd));
  }

  if ((Decoded[Count - 1].Kind == OcA64Br) || (Decoded[Count - 1].Kind == OcA64Blr) ||
      (Decoded[Count - 1].Kind == OcA64Ret)) {
    EmitIndirectPc (&Context, Decoded[Count - 1].Rn, Decoded[Count - 1].Kind == OcA64Blr, Count);
    *Written = (UINTN)(Context.code_ptr - Buffer);
    return EFI_SUCCESS;
  }

  if (Decoded[Count - 1].Kind == OcA64Bl) {
    EmitLink (&Context, Count);
  }

  if (Decoded[Count - 1].Kind == OcA64BCond) {
    EmitCondition (&Context, Decoded[Count - 1].Auxiliary);
    EmitSelectPc (&Context, JCC_JNE, (INT64)(Count * 4),
                  (INT64)((Count - 1) * 4) + Decoded[Count - 1].Immediate);
    *Written = (UINTN)(Context.code_ptr - Buffer);
    return EFI_SUCCESS;
  }

  if ((Decoded[Count - 1].Kind == OcA64Cb) || (Decoded[Count - 1].Kind == OcA64Tb)) {
    EmitCompareBranchPc (&Context, &Decoded[Count - 1], Count);
    *Written = (UINTN)(Context.code_ptr - Buffer);
    return EFI_SUCCESS;
  }

  PcDelta = ((Decoded[Count - 1].Kind == OcA64B) || (Decoded[Count - 1].Kind == OcA64Bl))
            ? (INT64)((Count - 1) * 4) + Decoded[Count - 1].Immediate
            : (INT64)(Count * 4);
  EmitPcDelta (&Context, PcDelta);
  *Written = (UINTN)(Context.code_ptr - Buffer);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
OcQemuEmitMemory (
  IN UINT32    Instruction,
  OUT UINT8   *Buffer,
  IN UINTN     Capacity,
  OUT UINTN   *Written
  )
{
  OC_A64_DECODED  D;
  TCGContext      Context;
  EFI_STATUS      Status;

  if (Written == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *Written = 0;
  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (Capacity < OC_QEMU_SCALAR_MIN_CAPACITY) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Status = OcA64Decode (Instruction, &D);
  if (EFI_ERROR (Status) || ((D.Kind != OcA64Ldr) && (D.Kind != OcA64Str)) ||
      (D.Width < 0) || (D.Width > 3) || (D.Writeback != 0) || (D.Unprivileged != 0) ||
      ((D.Sign != 0) && ((D.Kind != OcA64Ldr) || (D.Width == 3)))) {
    return EFI_UNSUPPORTED;
  }

  Context.code_ptr = Buffer;
  Context.carry_live = FALSE;
  if (D.Kind == OcA64Ldr) {
    // RDX holds the checked host RAM span. XZR discards the loaded value.
    if (D.Rd != 31) {
      INT32 Opcode;
      if (D.Sign != 0) {
        Opcode = D.Width == 0 ? OPC_MOVSBL : D.Width == 1 ? OPC_MOVSWL : OPC_MOVSLQ;
        // QEMU's ext flag requests a final zero-extension from 32 bits.
        if (D.Extend == 0) {
          Opcode |= P_REXW;
        }
      } else {
        Opcode = D.Width == 0 ? OPC_MOVZBL : D.Width == 1 ? OPC_MOVZWL :
                 D.Width == 2 ? OPC_MOVL_GvEv : OPC_MOVL_GvEv | P_REXW;
      }

      tcg_out_modrm_offset (&Context, Opcode, 0, 2, 0);
      EmitStateStore (&Context, RegisterOffset (D.Rd));
    }
  } else {
    if (D.Rd == 31) {
      EmitConstant (&Context, 0, 0);
    } else {
      EmitStateLoad (&Context, RegisterOffset (D.Rd), TRUE);
    }

    tcg_out_modrm_offset (&Context,
                         D.Width == 0 ? OPC_MOVB_EvGv :
                         D.Width == 1 ? OPC_MOVL_EvGv | P_DATA16 :
                         D.Width == 2 ? OPC_MOVL_EvGv : OPC_MOVL_EvGv | P_REXW,
                         0, 2, 0);
  }

  EmitPcDelta (&Context, 4);
  *Written = (UINTN)(Context.code_ptr - Buffer);
  return EFI_SUCCESS;
}
