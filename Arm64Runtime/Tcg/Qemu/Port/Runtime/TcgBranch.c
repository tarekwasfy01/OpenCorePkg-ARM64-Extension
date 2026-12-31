/*
 * A64 branch conditions and link semantics lowered through QEMU TCG IR.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "tcg/tcg.h"
#include "tcg/tcg-temp-internal.h"
#define TARGET_LONG_BITS 64
#include "tcg/tcg-op.h"
#include "TcgBranch.h"

static void Flag(TCGv_i64 dst, unsigned bit)
{
    tcg_gen_ld_i64(dst, tcg_env, 33 * 8);
    tcg_gen_shri_i64(dst, dst, bit);
    tcg_gen_andi_i64(dst, dst, 1);
}

/* Produce the architectural condition as a 0/1 value. */
void OcTcgCondition(TCGv_i64 result, TCGv_i64 tmp, unsigned cond)
{
    switch (cond >> 1) {
    case 0: Flag(result, 30); break;
    case 1: Flag(result, 29); break;
    case 2: Flag(result, 31); break;
    case 3: Flag(result, 28); break;
    case 4:
        Flag(result, 29); Flag(tmp, 30);
        tcg_gen_xori_i64(tmp, tmp, 1);
        tcg_gen_and_i64(result, result, tmp);
        break;
    case 5:
        Flag(result, 31); Flag(tmp, 28);
        tcg_gen_xor_i64(result, result, tmp);
        tcg_gen_xori_i64(result, result, 1);
        break;
    case 6:
        Flag(result, 31); Flag(tmp, 28);
        tcg_gen_xor_i64(result, result, tmp);
        tcg_gen_xori_i64(result, result, 1);
        Flag(tmp, 30);
        tcg_gen_xori_i64(tmp, tmp, 1);
        tcg_gen_and_i64(result, result, tmp);
        break;
    default: tcg_gen_movi_i64(result, 1); return; /* AL and NV */
    }
    if (cond & 1) tcg_gen_xori_i64(result, result, 1);
}

void OcTcgEmitBranch(const OcProbeInstruction *d, unsigned count)
{
    TCGv_i64 pc = tcg_temp_new_i64(), test = tcg_temp_new_i64();
    TCGv_i64 tmp = tcg_temp_new_i64();
    bool indirect = d->kind == OcProbeBr || d->kind == OcProbeBlr || d->kind == OcProbeRet;
    bool conditional = d->kind == OcProbeBCond || d->kind == OcProbeCb || d->kind == OcProbeTb;

    if (indirect) {
        if (d->rn == 31) tcg_gen_movi_i64(pc, 0);
        else tcg_gen_ld_i64(pc, tcg_env, d->rn * 8);
    } else {
        tcg_gen_ld_i64(pc, tcg_env, 32 * 8);
        if (conditional) {
            if (d->kind == OcProbeBCond) {
                OcTcgCondition(test, tmp, d->condition);
            } else {
                if (d->rn == 31) tcg_gen_movi_i64(test, 0);
                else tcg_gen_ld_i64(test, tcg_env, d->rn * 8);
                if (d->kind == OcProbeTb) {
                    tcg_gen_shri_i64(test, test, d->bit);
                    tcg_gen_andi_i64(test, test, 1);
                } else if (d->width == 32) {
                    tcg_gen_ext32u_i64(test, test);
                }
                tcg_gen_setcondi_i64(d->condition ? TCG_COND_NE : TCG_COND_EQ, test, test, 0);
            }
            int64_t taken = (int64_t)(count - 1) * 4 + d->immediate;
            tcg_gen_muli_i64(test, test, taken - (int64_t)count * 4);
            tcg_gen_addi_i64(test, test, count * 4);
            tcg_gen_add_i64(pc, pc, test);
        } else {
            tcg_gen_addi_i64(pc, pc, (int64_t)(count - 1) * 4 + d->immediate);
        }
    }
    if (d->kind == OcProbeBl || d->kind == OcProbeBlr) {
        tcg_gen_ld_i64(tmp, tcg_env, 32 * 8);
        tcg_gen_addi_i64(tmp, tmp, count * 4);
        tcg_gen_st_i64(tmp, tcg_env, 30 * 8);
    }
    tcg_gen_st_i64(pc, tcg_env, 32 * 8);
    tcg_temp_free_i64(tmp);
    tcg_temp_free_i64(test);
    tcg_temp_free_i64(pc);
}
