/*
 * Isolated A64 decoder to QEMU TCG IR to native x64 probe.
 * This is a bounded test translator, not the QEMU ARM system translator.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "tcg/tcg.h"
#include "tcg/tcg-temp-internal.h"
#define TARGET_LONG_BITS 64
#include "tcg/tcg-op.h"
#include "tcg/startup.h"
#include "exec/translation-block.h"
#include "tcg-internal.h"
#include "ProbeDecode.h"
#include "TcgMemory.h"
#include "TcgBranch.h"

extern void *oc_probe_code_buffer;
extern size_t oc_probe_code_size;
static TranslationBlock ProbeTb[128];
static size_t NextOffset;
static bool Initialized;

/* Update only NZCV, preserving the other bits of PSTATE. */
static void SetFlags(TCGv_i64 a, TCGv_i64 b, TCGv_i64 result, unsigned width,
                     bool sub)
{
    TCGv_i64 n = tcg_temp_new_i64(), z = tcg_temp_new_i64();
    TCGv_i64 c = tcg_temp_new_i64(), v = tcg_temp_new_i64();
    tcg_gen_shri_i64(n, result, width - 1);
    tcg_gen_andi_i64(n, n, 1);
    tcg_gen_setcondi_i64(TCG_COND_EQ, z, result, 0);
    if (sub) tcg_gen_setcond_i64(TCG_COND_GEU, c, a, b);
    else tcg_gen_setcond_i64(TCG_COND_LTU, c, result, a);
    /* Overflow is the sign bit of (a ^ result) & (a ^ b)
       for subtraction, or (a ^ result) & ~(a ^ b) for addition. */
    tcg_gen_xor_i64(v, a, b);
    if (!sub) tcg_gen_not_i64(v, v);
    tcg_gen_xor_i64(n, a, result);
    tcg_gen_and_i64(v, v, n);
    tcg_gen_shri_i64(v, v, width - 1);
    tcg_gen_andi_i64(v, v, 1);
    tcg_gen_shri_i64(n, result, width - 1);
    tcg_gen_andi_i64(n, n, 1);
    tcg_gen_shli_i64(n, n, 31);
    tcg_gen_shli_i64(z, z, 30);
    tcg_gen_shli_i64(c, c, 29);
    tcg_gen_shli_i64(v, v, 28);
    tcg_gen_or_i64(n, n, z);
    tcg_gen_or_i64(n, n, c);
    tcg_gen_or_i64(n, n, v);
    tcg_gen_ld_i64(z, tcg_env, 33 * sizeof(uint64_t));
    tcg_gen_andi_i64(z, z, ~(uint64_t)0xf0000000);
    tcg_gen_or_i64(n, n, z);
    tcg_gen_st_i64(n, tcg_env, 33 * sizeof(uint64_t));
    tcg_temp_free_i64(v); tcg_temp_free_i64(c);
    tcg_temp_free_i64(z); tcg_temp_free_i64(n);
}

/* State layout matches X[31], SP, PC, PSTATE. Initialize once per process.
 * All blocks must be prepared while the caller's code pages are writable. */
int OcTcgProbePrepare(void *buffer, size_t size, const unsigned *words,
                      size_t count, unsigned index)
{
    OcProbeInstruction decoded[16] = { 0 };
    TCGContext *s;
    TCGv_i64 value, original, operand;
    int length;

    if (!buffer || size < 8192 || !words || !count || count > 16 || index >= 128)
        return -1;
    if (ProbeTb[index].tc.ptr) return -1;
    for (size_t i = 0; i < count; i++) {
        if (OcProbeDecode(words[i], &decoded[i]) != 0) return -1;
        if (OcProbeIsBranch(decoded[i].kind) &&
            i + 1 != count) return -1;
    }
    if (!Initialized) {
        oc_probe_code_buffer = buffer;
        oc_probe_code_size = size;
        tcg_init(size, 0, 1);
        tcg_prologue_init();
        NextOffset = 4096;
        Initialized = true;
    }
    if (buffer != oc_probe_code_buffer || size != oc_probe_code_size ||
        NextOffset > size || size - NextOffset < 4096) return -1;
    s = tcg_ctx;
    ProbeTb[index].tc.ptr = (unsigned char *)buffer + NextOffset;
    ProbeTb[index].icount = count;
    s->gen_tb = &ProbeTb[index];
    tcg_func_start(s);
    value = tcg_temp_new_i64();
    original = tcg_temp_new_i64();
    operand = tcg_temp_new_i64();
    for (size_t i = 0; i < count; i++) {
        OcProbeInstruction d = decoded[i];
        tcg_gen_insn_start(i * 4, 0, 0);
        if (d.kind == OcProbeNop) continue;
        if (d.kind == OcProbeLdp || d.kind == OcProbeStp) {
            OcTcgEmitPair(&d);
            continue;
        }
        if (d.kind == OcProbeLdr || d.kind == OcProbeStr) {
            OcTcgEmitMemory(&d, i);
            if (d.writeback) {
                tcg_gen_ld_i64(value, tcg_env, d.rn*8);
                tcg_gen_addi_i64(value, value, d.delta);
                tcg_gen_st_i64(value, tcg_env, d.rn*8);
            }
            continue;
        }
        if (OcProbeIsBranch(d.kind)) continue;
        if (d.kind == OcProbeAdr || d.kind == OcProbeAdrp) {
            tcg_gen_ld_i64(value, tcg_env, 32 * sizeof(uint64_t));
            tcg_gen_addi_i64(value, value, i * 4);
            if (d.kind == OcProbeAdrp) {
                tcg_gen_andi_i64(value, value, ~(uint64_t)0xfff);
                tcg_gen_addi_i64(value, value, (int64_t)d.immediate * 4096);
            } else {
                tcg_gen_addi_i64(value, value, (int64_t)d.immediate);
            }
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd * sizeof(uint64_t));
            continue;
        }
        if (d.kind == OcProbeBitfield) {
            unsigned width = d.width, r = d.shift, sbit = (unsigned)d.delta;
            uint64_t full = width == 64 ? UINT64_MAX : UINT32_MAX;
            uint64_t low = sbit == 63 ? UINT64_MAX : (UINT64_C(1) << (sbit+1))-1;
            uint64_t wmask = r ? ((low >> r) | (low << (width-r))) & full : low;
            unsigned tbits = ((sbit-r) & (width-1)) + 1;
            uint64_t tmask = tbits == 64 ? UINT64_MAX : (UINT64_C(1) << tbits)-1;
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (width == 32) tcg_gen_ext32u_i64(original, original);
            if (r) {
                if (width == 64) tcg_gen_rotri_i64(operand, original, r);
                else {
                    tcg_gen_shli_i64(value, original, 32-r);
                    tcg_gen_shri_i64(operand, original, r);
                    tcg_gen_or_i64(operand, operand, value);
                }
            } else tcg_gen_mov_i64(operand, original);
            if (d.logic_op == 2) {
                uint64_t mask = wmask & tmask;
                tcg_gen_andi_i64(operand, operand, mask);
                if (d.rd != 31) tcg_gen_ld_i64(value, tcg_env, d.rd*8);
                else tcg_gen_movi_i64(value, 0);
                tcg_gen_andi_i64(value, value, ~mask);
                tcg_gen_or_i64(value, value, operand);
            } else {
                tcg_gen_andi_i64(operand, operand, wmask & tmask);
                if (d.logic_op == 1) {
                    tcg_gen_shri_i64(value, original, sbit);
                    tcg_gen_andi_i64(value, value, 1);
                    tcg_gen_neg_i64(value, value);
                    tcg_gen_andi_i64(value, value, ~tmask);
                } else tcg_gen_movi_i64(value, 0);
                tcg_gen_or_i64(value, value, operand);
            }
            if (width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            continue;
        }
        if (d.kind == OcProbeExt) {
            tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            switch (d.shift_type) {
            case 0: tcg_gen_ext8u_i64(operand, operand); break;
            case 1: tcg_gen_ext16u_i64(operand, operand); break;
            case 2: tcg_gen_ext32u_i64(operand, operand); break;
            case 3: break;
            case 4: tcg_gen_ext8s_i64(operand, operand); break;
            case 5: tcg_gen_ext16s_i64(operand, operand); break;
            case 6: tcg_gen_ext32s_i64(operand, operand); break;
            case 7: break;
            }
            if (d.shift) tcg_gen_shli_i64(operand, operand, d.shift);
            if (d.width == 32) {
                tcg_gen_ext32u_i64(original, original); tcg_gen_ext32u_i64(operand, operand);
            }
            if (d.invert) tcg_gen_sub_i64(value, original, operand);
            else tcg_gen_add_i64(value, original, operand);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.logic_op) SetFlags(original, operand, value, d.width, d.invert);
            if (d.rd != 31 || !d.logic_op) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            continue;
        }
        if (d.kind == OcProbeMulHigh) {
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            TCGv_i64 low = tcg_temp_new_i64();
            if (d.logic_op) tcg_gen_muls2_i64(low, value, original, operand);
            else tcg_gen_mulu2_i64(low, value, original, operand);
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            tcg_temp_free_i64(low);
            continue;
        }
        if (d.kind == OcProbeDiv) {
            TCGv_i64 zero = tcg_temp_new_i64(), safe = tcg_temp_new_i64();
            TCGv_i64 test = tcg_temp_new_i64(), tmp = tcg_temp_new_i64();
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            if (d.width == 32) {
                if (d.logic_op) {
                    tcg_gen_ext32s_i64(original, original); tcg_gen_ext32s_i64(operand, operand);
                } else {
                    tcg_gen_ext32u_i64(original, original); tcg_gen_ext32u_i64(operand, operand);
                }
            }
            tcg_gen_movi_i64(zero, 0);
            tcg_gen_setcond_i64(TCG_COND_EQ, test, operand, zero);
            if (d.logic_op) {
                tcg_gen_setcondi_i64(TCG_COND_EQ, tmp, operand, -1);
                tcg_gen_or_i64(test, test, tmp);
            }
            tcg_gen_movi_i64(tmp, 1);
            tcg_gen_movcond_i64(TCG_COND_NE, safe, test, zero, tmp, operand);
            if (d.logic_op) tcg_gen_div_i64(value, original, safe);
            else tcg_gen_divu_i64(value, original, safe);
            if (d.logic_op) {
                tcg_gen_setcondi_i64(TCG_COND_EQ, test, operand, -1);
                tcg_gen_neg_i64(tmp, original);
                tcg_gen_movcond_i64(TCG_COND_NE, value, test, zero, tmp, value);
            }
            tcg_gen_setcond_i64(TCG_COND_EQ, test, operand, zero);
            tcg_gen_movcond_i64(TCG_COND_NE, value, test, zero, zero, value);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            tcg_temp_free_i64(tmp); tcg_temp_free_i64(test);
            tcg_temp_free_i64(safe); tcg_temp_free_i64(zero);
            continue;
        }
        if (d.kind == OcProbeShiftVar) {
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            tcg_gen_andi_i64(operand, operand, d.width-1);
            if (d.width == 32) tcg_gen_ext32u_i64(original, original);
            if (d.logic_op == 0) tcg_gen_shl_i64(value, original, operand);
            else if (d.logic_op == 1) tcg_gen_shr_i64(value, original, operand);
            else if (d.logic_op == 2) {
                if (d.width == 32) tcg_gen_ext32s_i64(original, original);
                tcg_gen_sar_i64(value, original, operand);
            } else if (d.width == 64) tcg_gen_rotr_i64(value, original, operand);
            else {
                TCGv_i64 tmp = tcg_temp_new_i64();
                tcg_gen_shr_i64(value, original, operand);
                tcg_gen_neg_i64(tmp, operand);
                tcg_gen_andi_i64(tmp, tmp, 31);
                tcg_gen_shl_i64(tmp, original, tmp);
                /* A zero shift must not duplicate bits outside the word. */
                tcg_gen_or_i64(value, value, tmp);
                tcg_temp_free_i64(tmp);
            }
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            continue;
        }
        if (d.kind == OcProbeCcmp) {
            TCGv_i64 test = tcg_temp_new_i64(), tmp = tcg_temp_new_i64();
            OcTcgCondition(test, tmp, d.condition);
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.logic_op) tcg_gen_movi_i64(operand, d.rm);
            else if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            if (d.width == 32) {
                tcg_gen_ext32u_i64(original, original); tcg_gen_ext32u_i64(operand, operand);
            }
            if (d.invert) tcg_gen_sub_i64(value, original, operand);
            else tcg_gen_add_i64(value, original, operand);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            SetFlags(original, operand, value, d.width, d.invert);
            tcg_gen_ld_i64(value, tcg_env, 33*8);
            tcg_gen_andi_i64(tmp, value, ~(uint64_t)0xf0000000);
            tcg_gen_ori_i64(tmp, tmp, (uint64_t)d.bit << 28);
            tcg_gen_movi_i64(operand, 0);
            tcg_gen_movcond_i64(TCG_COND_NE, value, test, operand, value, tmp);
            tcg_gen_st_i64(value, tcg_env, 33*8);
            tcg_temp_free_i64(tmp); tcg_temp_free_i64(test);
            continue;
        }
        if (d.kind == OcProbeCarry) {
            TCGv_i64 carry = tcg_temp_new_i64(), tmp = tcg_temp_new_i64();
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            if (d.width == 32) {
                tcg_gen_ext32u_i64(original, original); tcg_gen_ext32u_i64(operand, operand);
            }
            tcg_gen_ld_i64(carry, tcg_env, 33*8);
            tcg_gen_shri_i64(carry, carry, 29);
            tcg_gen_andi_i64(carry, carry, 1);
            if (d.invert) tcg_gen_not_i64(operand, operand);
            tcg_gen_add_i64(value, original, operand);
            tcg_gen_add_i64(value, value, carry);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.logic_op) {
                /* Set N, Z and V using the original operands. */
                if (d.invert) tcg_gen_not_i64(operand, operand);
                SetFlags(original, operand, value, d.width, d.invert);
                /* Carry out is the high bit of the majority of a, b and ~result.
                   For subtraction b is the complemented source. */
                if (!d.invert) tcg_gen_mov_i64(tmp, operand);
                else tcg_gen_not_i64(tmp, operand);
                tcg_gen_and_i64(carry, original, tmp);
                tcg_gen_or_i64(tmp, original, tmp);
                tcg_gen_not_i64(original, value);
                tcg_gen_and_i64(tmp, tmp, original);
                tcg_gen_or_i64(carry, carry, tmp);
                tcg_gen_shri_i64(carry, carry, d.width-1);
                tcg_gen_andi_i64(carry, carry, 1);
                tcg_gen_shli_i64(carry, carry, 29);
                tcg_gen_ld_i64(tmp, tcg_env, 33*8);
                tcg_gen_andi_i64(tmp, tmp, ~(uint64_t)(1U<<29));
                tcg_gen_or_i64(tmp, tmp, carry);
                tcg_gen_st_i64(tmp, tcg_env, 33*8);
            }
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            tcg_temp_free_i64(tmp); tcg_temp_free_i64(carry);
            continue;
        }
        if (d.kind == OcProbeMadd) {
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            if (d.logic_op == 1) {
                tcg_gen_ext32s_i64(original, original); tcg_gen_ext32s_i64(operand, operand);
            } else if (d.logic_op == 2 || d.width == 32) {
                tcg_gen_ext32u_i64(original, original); tcg_gen_ext32u_i64(operand, operand);
            }
            tcg_gen_mul_i64(value, original, operand);
            if (d.rt2 == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rt2*8);
            if (d.invert) tcg_gen_sub_i64(value, original, value);
            else tcg_gen_add_i64(value, original, value);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            continue;
        }
        if (d.kind == OcProbeCsel) {
            TCGv_i64 test = tcg_temp_new_i64(), tmp = tcg_temp_new_i64();
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            if (d.invert) tcg_gen_not_i64(operand, operand);
            if (d.delta) tcg_gen_addi_i64(operand, operand, 1);
            OcTcgCondition(test, tmp, d.condition);
            tcg_gen_movi_i64(tmp, 0);
            tcg_gen_movcond_i64(TCG_COND_NE, value, test, tmp, original, operand);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd*8);
            tcg_temp_free_i64(tmp); tcg_temp_free_i64(test);
            continue;
        }
        if (d.kind == OcProbeLogic) {
            if (d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn*8);
            if (d.logic_immediate) tcg_gen_movi_i64(operand, d.mask);
            else if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
            else tcg_gen_ld_i64(operand, tcg_env, d.rm*8);
            if (d.width == 32) {
                tcg_gen_ext32u_i64(original, original);
                tcg_gen_ext32u_i64(operand, operand);
            }
            if (d.shift_type == 0) tcg_gen_shli_i64(operand, operand, d.shift);
            else if (d.shift_type == 1) tcg_gen_shri_i64(operand, operand, d.shift);
            else if (d.shift_type == 2) {
                if (d.width == 32) tcg_gen_ext32s_i64(operand, operand);
                tcg_gen_sari_i64(operand, operand, d.shift);
            } else if (d.shift) {
                if (d.width == 64) tcg_gen_rotri_i64(operand, operand, d.shift);
                else {
                    tcg_gen_shli_i64(value, operand, 32-d.shift);
                    tcg_gen_shri_i64(operand, operand, d.shift);
                    tcg_gen_or_i64(operand, operand, value);
                }
            }
            if (d.width == 32) tcg_gen_ext32u_i64(operand, operand);
            if (d.invert) tcg_gen_not_i64(operand, operand);
            if (d.logic_op == 1) tcg_gen_or_i64(value, original, operand);
            else if (d.logic_op == 2) tcg_gen_xor_i64(value, original, operand);
            else tcg_gen_and_i64(value, original, operand);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (d.logic_op == 3) {
                TCGv_i64 flags = tcg_temp_new_i64(), tmp = tcg_temp_new_i64();
                tcg_gen_shri_i64(flags, value, d.width-1);
                tcg_gen_andi_i64(flags, flags, 1);
                tcg_gen_shli_i64(flags, flags, 31);
                tcg_gen_setcondi_i64(TCG_COND_EQ, tmp, value, 0);
                tcg_gen_shli_i64(tmp, tmp, 30);
                tcg_gen_or_i64(flags, flags, tmp);
                tcg_gen_ld_i64(tmp, tcg_env, 33*8);
                tcg_gen_andi_i64(tmp, tmp, ~(uint64_t)0xf0000000);
                tcg_gen_or_i64(flags, flags, tmp);
                tcg_gen_st_i64(flags, tcg_env, 33*8);
                tcg_temp_free_i64(tmp); tcg_temp_free_i64(flags);
            }
            if (d.rd != 31 || (d.logic_immediate && d.logic_op != 3))
                tcg_gen_st_i64(value, tcg_env, d.rd*8);
            continue;
        }
        if (d.kind == OcProbeMovz || d.kind == OcProbeMovn) {
            tcg_gen_movi_i64(value, (d.kind == OcProbeMovn && d.width == 64) ?
                ~((uint64_t)(unsigned)d.immediate << d.shift) :
                (d.kind == OcProbeMovn ? (uint32_t)~((uint32_t)d.immediate << d.shift) :
                 (uint64_t)(unsigned)d.immediate << d.shift));
        } else if (d.kind == OcProbeMovk) {
            tcg_gen_ld_i64(value, tcg_env, d.rd * sizeof(uint64_t));
            tcg_gen_andi_i64(value, value, ~((uint64_t)0xffff << d.shift));
            tcg_gen_ori_i64(value, value, (uint64_t)(unsigned)d.immediate << d.shift);
        } else {
            bool reg = d.kind >= OcProbeAddReg && d.kind <= OcProbeSubsReg;
            bool sub = d.kind == OcProbeSub || d.kind == OcProbeSubs ||
                       d.kind == OcProbeSubReg || d.kind == OcProbeSubsReg;
            bool flags = d.kind == OcProbeAdds || d.kind == OcProbeSubs ||
                         d.kind == OcProbeAddsReg || d.kind == OcProbeSubsReg;
            if (reg && d.rn == 31) tcg_gen_movi_i64(original, 0);
            else tcg_gen_ld_i64(original, tcg_env, d.rn * sizeof(uint64_t));
            if (d.width == 32) tcg_gen_ext32u_i64(original, original);
            if (!reg) tcg_gen_movi_i64(operand, (uint64_t)d.immediate);
            else {
                if (d.rm == 31) tcg_gen_movi_i64(operand, 0);
                else tcg_gen_ld_i64(operand, tcg_env, d.rm * sizeof(uint64_t));
                if (d.width == 32) tcg_gen_ext32u_i64(operand, operand);
                if (d.shift_type == 0) tcg_gen_shli_i64(operand, operand, d.shift);
                else if (d.shift_type == 1) tcg_gen_shri_i64(operand, operand, d.shift);
                else {
                    if (d.width == 32) tcg_gen_ext32s_i64(operand, operand);
                    tcg_gen_sari_i64(operand, operand, d.shift);
                }
                if (d.width == 32) tcg_gen_ext32u_i64(operand, operand);
            }
            if (sub) tcg_gen_sub_i64(value, original, operand);
            else tcg_gen_add_i64(value, original, operand);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (flags) SetFlags(original, operand, value, d.width, sub);
        }
        if (d.width == 32) tcg_gen_ext32u_i64(value, value);
        if (d.rd != 31 || d.kind == OcProbeAdd || d.kind == OcProbeSub)
            tcg_gen_st_i64(value, tcg_env, d.rd * sizeof(uint64_t));
    }
    if (OcProbeIsBranch(decoded[count - 1].kind)) {
        OcTcgEmitBranch(&decoded[count - 1], count);
    } else {
        tcg_gen_ld_i64(value, tcg_env, 32 * sizeof(uint64_t));
        tcg_gen_addi_i64(value, value, count * 4);
        tcg_gen_st_i64(value, tcg_env, 32 * sizeof(uint64_t));
    }
    tcg_temp_free_i64(operand);
    tcg_temp_free_i64(original);
    tcg_temp_free_i64(value);
    tcg_gen_exit_tb(NULL, 0);
    length = tcg_gen_code(s, &ProbeTb[index], 0);
    if (length <= 0 || (size_t)length > size - NextOffset) return -1;
    NextOffset = (NextOffset + (size_t)length + 15) & ~(size_t)15;
    return length;
}

uintptr_t OcTcgProbeExecute(void *state, unsigned index)
{
    if (!Initialized || index >= 128 || !ProbeTb[index].tc.ptr) __builtin_trap();
    return tcg_qemu_tb_exec((CPUArchState *)state, ProbeTb[index].tc.ptr);
}

/* Reuse the generated-code area after all previously emitted blocks stop
 * executing. The prologue remains at the beginning of the same allocation. */
void OcTcgProbeResetBlocks(void)
{
    if (!Initialized) return;
    memset(ProbeTb, 0, sizeof(ProbeTb));
    NextOffset = 4096;
}

/* The caller must own the sole TCG context and have stopped execution. */
extern void OcTcgHostReset(void);
void OcTcgProbeRelease(void)
{
    Initialized = false;
    NextOffset = 0;
    memset(ProbeTb, 0, sizeof(ProbeTb));
    oc_probe_code_buffer = NULL;
    oc_probe_code_size = 0;
    OcTcgHostReset();
}
