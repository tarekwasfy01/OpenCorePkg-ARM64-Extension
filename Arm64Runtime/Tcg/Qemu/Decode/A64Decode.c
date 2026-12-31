/** @file
  QEMU decoder adapter. No instruction execution or TCG emission occurs here.
  The bitfield helpers below are from QEMU include/qemu/bitops.h.
  SPDX-License-Identifier: GPL-2.0-or-later
  QEMU bitfield helpers: LGPL-2.1-or-later, see ../COPYING.LIB.
**/
#include "A64Decode.h"

typedef UINT32 uint32_t;
typedef INT32 int32_t;
typedef _Bool bool;
#define true  1
#define false 0
#define assert(Expression) ((void)0)

static inline uint32_t extract32(uint32_t value, int start, int length)
{
    assert(start >= 0 && length > 0 && length <= 32 - start);
    return (value >> start) & (~0U >> (32 - length));
}

static inline int32_t sextract32(uint32_t value, int start, int length)
{
    assert(start >= 0 && length > 0 && length <= 32 - start);
    return ((int32_t)(value << (32 - length - start))) >> (32 - length);
}

static inline uint32_t deposit32(uint32_t value, int start, int length,
                                 uint32_t fieldval)
{
    uint32_t mask;
    assert(start >= 0 && length > 0 && length <= 32 - start);
    mask = (~0U >> (32 - length)) << start;
    return (value & ~mask) | ((fieldval << start) & mask);
}

typedef struct {
  OC_A64_DECODED Result;
} DisasContext;

// QEMU's field-transform callbacks, from target/arm/tcg/translate.h and
// translate-a64.c. The decoder only invokes these with its generated fields.
#define FIELD_TRANSFORM(Name, Expression) \
  static inline int Name(DisasContext *s, int x) { (void)s; return (Expression); }
FIELD_TRANSFORM(plus_1, x + 1)
FIELD_TRANSFORM(plus_2, x + 2)
FIELD_TRANSFORM(rsub_16, 16 - x)
FIELD_TRANSFORM(rsub_32, 32 - x)
FIELD_TRANSFORM(rsub_64, 64 - x)
FIELD_TRANSFORM(rsub_8, 8 - x)
FIELD_TRANSFORM(shl_12, (UINT32)x << 12)
FIELD_TRANSFORM(times_4, x * 4)
FIELD_TRANSFORM(times_8, x * 8)
FIELD_TRANSFORM(xor_2, x ^ 2)
FIELD_TRANSFORM(scale_by_log2_tag_granule, (UINT32)x << 4)

static inline int uimm_scaled(DisasContext *s, int x)
{
    unsigned imm = x >> 3;
    unsigned scale = extract32(x, 0, 3);
    (void)s;
    return imm << scale;
}

#include "decode-a64.c.inc"
#include "unsupported.c.inc"

// The decoder returns a signed 21-bit immediate before the ADRP scale.
#define PCREL_CALLBACK(Name, KindValue) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = KindValue; ctx->Result.Rd = a->rd; \
    ctx->Result.Immediate = a->imm; return true; \
  }
PCREL_CALLBACK(ADR, OcA64Adr)
PCREL_CALLBACK(ADRP, OcA64Adrp)

#define ARITH_CALLBACK(Name, KindValue) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = KindValue; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Immediate = a->imm; \
    ctx->Result.Width = a->sf ? 64 : 32; return true; \
  }
ARITH_CALLBACK(ADD_i, OcA64Add)
ARITH_CALLBACK(ADDS_i, OcA64Adds)
ARITH_CALLBACK(SUB_i, OcA64Sub)
ARITH_CALLBACK(SUBS_i, OcA64Subs)

/* Bitfield operations use the architectural rotate and mask fields. */
#define BITFIELD_CALLBACK(Name, Operation) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    if (a->immr >= (a->sf ? 64 : 32) || a->imms >= (a->sf ? 64 : 32)) return false; \
    ctx->Result.Kind = OcA64Bitfield; ctx->Result.LogicOp = Operation; \
    ctx->Result.Rd = a->rd; ctx->Result.Rn = a->rn; \
    ctx->Result.Width = a->sf ? 64 : 32; \
    ctx->Result.ShiftAmount = a->immr; ctx->Result.Bit = a->imms; return true; \
  }
BITFIELD_CALLBACK(UBFM, 0)
BITFIELD_CALLBACK(SBFM, 1)
BITFIELD_CALLBACK(BFM, 2)
#define EXT_ARITH(Name, Sub, Flags) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    if (a->sa > 4 || (!a->sf && (a->st & 3) == 3)) return false; \
    ctx->Result.Kind = OcA64Ext; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; \
    ctx->Result.Width = a->sf ? 64 : 32; ctx->Result.ShiftAmount = a->sa; \
    ctx->Result.ShiftType = a->st; ctx->Result.Invert = Sub; ctx->Result.LogicOp = Flags; \
    return true; \
  }
EXT_ARITH(ADD_ext, 0, 0)
EXT_ARITH(ADDS_ext, 0, 1)
EXT_ARITH(SUB_ext, 1, 0)
EXT_ARITH(SUBS_ext, 1, 1)
#define MUL_HIGH(Name, Signed) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = OcA64MulHigh; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; \
    ctx->Result.Width = 64; ctx->Result.LogicOp = Signed; return true; \
  }
MUL_HIGH(SMULH, 1)
MUL_HIGH(UMULH, 0)
#define DIV_OP(Name, Signed) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = OcA64Div; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; \
    ctx->Result.Width = a->sf ? 64 : 32; ctx->Result.LogicOp = Signed; return true; \
  }
DIV_OP(UDIV, 0)
DIV_OP(SDIV, 1)
#define VAR_SHIFT(Name, Op) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = OcA64ShiftVar; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; \
    ctx->Result.Width = a->sf ? 64 : 32; ctx->Result.LogicOp = Op; return true; \
  }
VAR_SHIFT(LSLV, 0)
VAR_SHIFT(LSRV, 1)
VAR_SHIFT(ASRV, 2)
VAR_SHIFT(RORV, 3)
static bool trans_CCMP(DisasContext *ctx, arg_CCMP *a) {
  ctx->Result.Kind = OcA64Ccmp; ctx->Result.Rn = a->rn;
  ctx->Result.Rm = a->y; ctx->Result.Width = a->sf ? 64 : 32;
  ctx->Result.Auxiliary = a->cond; ctx->Result.Invert = a->op;
  ctx->Result.LogicOp = a->imm; ctx->Result.Bit = a->nzcv;
  return true;
}
#define CARRY_OP(Name, Sub, Flags) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = OcA64Carry; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; \
    ctx->Result.Width = a->sf ? 64 : 32; ctx->Result.Invert = Sub; \
    ctx->Result.LogicOp = Flags; return true; \
  }
CARRY_OP(ADC, 0, 0)
CARRY_OP(ADCS, 0, 1)
CARRY_OP(SBC, 1, 0)
CARRY_OP(SBCS, 1, 1)
/* Multiply and accumulate, including signed and unsigned widening forms. */
#define MUL_ACC(Name, Bits, Sub, Long) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = OcA64Madd; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; ctx->Result.Rt2 = a->ra; \
    ctx->Result.Width = Bits; ctx->Result.Invert = Sub; ctx->Result.LogicOp = Long; \
    return true; \
  }
MUL_ACC(MADD_w, 32, 0, 0)
MUL_ACC(MSUB_w, 32, 1, 0)
MUL_ACC(MADD_x, 64, 0, 0)
MUL_ACC(MSUB_x, 64, 1, 0)
MUL_ACC(SMADDL, 64, 0, 1)
MUL_ACC(SMSUBL, 64, 1, 1)
MUL_ACC(UMADDL, 64, 0, 2)
MUL_ACC(UMSUBL, 64, 1, 2)
static bool trans_CSEL(DisasContext *ctx, arg_CSEL *a) {
  ctx->Result.Kind = OcA64Csel;
  ctx->Result.Rd = a->rd; ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm;
  ctx->Result.Width = a->sf ? 64 : 32;
  ctx->Result.Auxiliary = a->cond;
  ctx->Result.Invert = a->else_inv; ctx->Result.Bit = a->else_inc;
  return true;
}
/* Decode the repeated rotated bit pattern of a logical immediate. */
static bool LogicMask (int dbm, int width, UINT64 *mask) {
  unsigned n = (dbm >> 12) & 1, r = (dbm >> 6) & 63, s = dbm & 63;
  unsigned pattern = (n << 6) | ((~s) & 63), len = 0;
  if (!pattern || (width == 32 && n)) return false;
  while ((pattern >> (len + 1)) != 0) ++len;
  if (len < 1) return false;
  unsigned size = 1U << len, levels = size - 1;
  s &= levels; r &= levels;
  if (s == levels) return false;
  UINT64 element = (1ULL << (s + 1)) - 1;
  UINT64 full = size == 64 ? ~0ULL : (1ULL << size) - 1;
  if (r) element = ((element >> r) | (element << (size - r))) & full;
  *mask = 0;
  for (unsigned i = 0; i < (unsigned)width; i += size) *mask |= element << i;
  return true;
}
#define LOG_IMM(Name, Op) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    int width = a->sf ? 64 : 32; \
    if (!LogicMask(a->dbm, width, &ctx->Result.Mask)) return false; \
    ctx->Result.Kind = OcA64Logic; ctx->Result.LogicOp = Op; \
    ctx->Result.Rd = a->rd; ctx->Result.Rn = a->rn; ctx->Result.Width = width; \
    ctx->Result.LogicImmediate = 1; return true; \
  }
LOG_IMM(AND_i, 0)
LOG_IMM(ORR_i, 1)
LOG_IMM(EOR_i, 2)
LOG_IMM(ANDS_i, 3)
/* Logical shifted register, including the inverted second operand. */
#define LOGIC_CALLBACK(Name, Operation) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    if (a->sa >= (a->sf ? 64 : 32)) return false; \
    ctx->Result.Kind = OcA64Logic; ctx->Result.LogicOp = Operation; \
    ctx->Result.Rd = a->rd; ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; \
    ctx->Result.Width = a->sf ? 64 : 32; ctx->Result.Invert = a->n; \
    ctx->Result.ShiftType = a->st; ctx->Result.ShiftAmount = a->sa; return true; \
  }
LOGIC_CALLBACK(AND_r, 0)
LOGIC_CALLBACK(ORR_r, 1)
LOGIC_CALLBACK(EOR_r, 2)
LOGIC_CALLBACK(ANDS_r, 3)
/* Shifted-register arithmetic uses XZR for register 31. */
#define REG_ARITH_CALLBACK(Name, KindValue) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    if (a->st == 3 || a->sa >= (a->sf ? 64 : 32)) return false; \
    ctx->Result.Kind = KindValue; ctx->Result.Rd = a->rd; \
    ctx->Result.Rn = a->rn; ctx->Result.Rm = a->rm; \
    ctx->Result.Width = a->sf ? 64 : 32; \
    ctx->Result.ShiftType = a->st; ctx->Result.ShiftAmount = a->sa; return true; \
  }
REG_ARITH_CALLBACK(ADD_r, OcA64AddReg)
REG_ARITH_CALLBACK(ADDS_r, OcA64AddsReg)
REG_ARITH_CALLBACK(SUB_r, OcA64SubReg)
REG_ARITH_CALLBACK(SUBS_r, OcA64SubsReg)
#define MOV_CALLBACK(Name, KindValue) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = KindValue; ctx->Result.Rd = a->rd; \
    ctx->Result.Immediate = a->imm; ctx->Result.Width = a->sf ? 64 : 32; \
    ctx->Result.Auxiliary = a->hw; return true; \
  }
MOV_CALLBACK(MOVN, OcA64Movn)
MOV_CALLBACK(MOVZ, OcA64Movz)
MOV_CALLBACK(MOVK, OcA64Movk)

static bool trans_B(DisasContext *ctx, arg_B *a)
{
  ctx->Result.Kind = OcA64B;
  ctx->Result.Immediate = a->imm;
  return true;
}

static bool trans_BL(DisasContext *ctx, arg_BL *a)
{
  ctx->Result.Kind = OcA64Bl;
  ctx->Result.Immediate = a->imm;
  return true;
}

#define INDIRECT_CALLBACK(Name, KindValue) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = KindValue; ctx->Result.Rn = a->rn; return true; \
  }
INDIRECT_CALLBACK(BR, OcA64Br)
INDIRECT_CALLBACK(BLR, OcA64Blr)
INDIRECT_CALLBACK(RET, OcA64Ret)

static bool trans_NOP(DisasContext *ctx, arg_NOP *a)
{
  (void)a;
  ctx->Result.Kind = OcA64Nop;
  return true;
}

static bool trans_CBZ(DisasContext *ctx, arg_CBZ *a)
{
  ctx->Result.Kind = OcA64Cb;
  ctx->Result.Rn = a->rt;
  ctx->Result.Width = a->sf ? 64 : 32;
  ctx->Result.Auxiliary = a->nz;
  ctx->Result.Immediate = a->imm;
  return true;
}

static bool trans_TBZ(DisasContext *ctx, arg_TBZ *a)
{
  ctx->Result.Kind = OcA64Tb;
  ctx->Result.Rn = a->rt;
  ctx->Result.Bit = a->bitpos;
  ctx->Result.Auxiliary = a->nz;
  ctx->Result.Immediate = a->imm;
  return true;
}

static bool trans_B_cond(DisasContext *ctx, arg_B_cond *a)
{
  ctx->Result.Kind = OcA64BCond;
  ctx->Result.Immediate = a->imm;
  ctx->Result.Auxiliary = a->cond;
  ctx->Result.BranchConsistent = a->c;
  return true;
}

/* Integer load/store pairs. Reject constrained-unpredictable overlaps and
   signed word pairs until their architectural behavior is implemented. */
#define PAIR_CALLBACK(Name, KindValue, Load) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    if (a->sign || (Load && a->rt == a->rt2) || \
        (a->w && a->rn != 31 && (a->rn == a->rt || a->rn == a->rt2))) return false; \
    ctx->Result.Kind = KindValue; ctx->Result.Rd = a->rt; \
    ctx->Result.Rt2 = a->rt2; ctx->Result.Rn = a->rn; \
    ctx->Result.Width = a->sz; ctx->Result.Writeback = a->w; \
    ctx->Result.PostIndex = a->p; ctx->Result.PairDelta = a->imm * (1 << a->sz); \
    ctx->Result.Immediate = a->p ? 0 : ctx->Result.PairDelta; return true; \
  }
PAIR_CALLBACK(STP, OcA64Stp, 0)
PAIR_CALLBACK(LDP, OcA64Ldp, 1)

#define MEM_CALLBACK(Name, KindValue) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    ctx->Result.Kind = KindValue; ctx->Result.Rd = a->rt; \
    ctx->Result.Rn = a->rn; ctx->Result.Immediate = a->imm; \
    ctx->Result.Width = a->sz; ctx->Result.Sign = a->sign; \
    ctx->Result.Writeback = a->w; ctx->Result.PostIndex = a->p; \
    ctx->Result.Unprivileged = a->unpriv; ctx->Result.Extend = a->ext; \
    return true; \
  }
MEM_CALLBACK(LDR_i, OcA64Ldr)
MEM_CALLBACK(STR_i, OcA64Str)

/* Register offset addressing supports UXTW, LSL, SXTW and SXTX. */
#define REG_MEM_CALLBACK(Name, KindValue) \
  static bool trans_##Name(DisasContext *ctx, arg_##Name *a) { \
    if (a->opt != 2 && a->opt != 3 && a->opt != 6 && a->opt != 7) return false; \
    ctx->Result.Kind = KindValue; ctx->Result.Rd = a->rt; ctx->Result.Rn = a->rn; \
    ctx->Result.Rm = a->rm; ctx->Result.Width = a->sz; ctx->Result.Sign = a->sign; \
    ctx->Result.Extend = a->ext; ctx->Result.RegOffset = 1; \
    ctx->Result.OffsetOption = a->opt; ctx->Result.OffsetShift = a->s ? a->sz : 0; \
    return true; \
  }
REG_MEM_CALLBACK(STR, OcA64Str)
REG_MEM_CALLBACK(LDR, OcA64Ldr)

EFI_STATUS
EFIAPI
OcA64Decode (
  IN UINT32            Instruction,
  OUT OC_A64_DECODED   *Decoded
  )
{
  DisasContext ctx = { 0 };
  if (Decoded == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (!disas_a64 (&ctx, Instruction)) {
    return EFI_UNSUPPORTED;
  }

  // QEMU also maps several hints to NOP. Only accept the architectural NOP.
  if ((ctx.Result.Kind == OcA64Nop) && (Instruction != 0xD503201F)) {
    return EFI_UNSUPPORTED;
  }

  *Decoded = ctx.Result;
  return EFI_SUCCESS;
}
