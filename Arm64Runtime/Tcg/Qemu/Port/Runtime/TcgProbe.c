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
static void SetFlags(TCGv_i64 a, TCGv_i64 result, int imm, unsigned width,
                     bool sub)
{
    TCGv_i64 n = tcg_temp_new_i64(), z = tcg_temp_new_i64();
    TCGv_i64 c = tcg_temp_new_i64(), v = tcg_temp_new_i64();
    tcg_gen_shri_i64(n, result, width - 1);
    tcg_gen_andi_i64(n, n, 1);
    tcg_gen_setcondi_i64(TCG_COND_EQ, z, result, 0);
    if (sub) {
        tcg_gen_setcondi_i64(TCG_COND_GEU, c, a, (uint64_t)imm);
        tcg_gen_andc_i64(v, a, result);
    } else {
        tcg_gen_setcond_i64(TCG_COND_LTU, c, result, a);
        tcg_gen_andc_i64(v, result, a);
    }
    tcg_gen_shri_i64(v, v, width - 1);
    tcg_gen_andi_i64(v, v, 1);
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
    TCGv_i64 value, original;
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
    for (size_t i = 0; i < count; i++) {
        OcProbeInstruction d = decoded[i];
        tcg_gen_insn_start(i * 4, 0, 0);
        if (d.kind == OcProbeNop) continue;
        if (d.kind == OcProbeLdr || d.kind == OcProbeStr) {
            OcTcgEmitMemory(&d, i);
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
        if (d.kind == OcProbeMovz) {
            tcg_gen_movi_i64(value, (uint64_t)(unsigned)d.immediate << d.shift);
        } else if (d.kind == OcProbeMovk) {
            tcg_gen_ld_i64(value, tcg_env, d.rd * sizeof(uint64_t));
            tcg_gen_andi_i64(value, value, ~((uint64_t)0xffff << d.shift));
            tcg_gen_ori_i64(value, value, (uint64_t)(unsigned)d.immediate << d.shift);
        } else {
            bool sub = d.kind == OcProbeSub || d.kind == OcProbeSubs;
            bool flags = d.kind == OcProbeAdds || d.kind == OcProbeSubs;
            tcg_gen_ld_i64(original, tcg_env, d.rn * sizeof(uint64_t));
            if (d.width == 32) tcg_gen_ext32u_i64(original, original);
            tcg_gen_addi_i64(value, original, sub ? -(int64_t)d.immediate : d.immediate);
            if (d.width == 32) tcg_gen_ext32u_i64(value, value);
            if (flags) SetFlags(original, value, d.immediate, d.width, sub);
        }
        if (d.width == 32) tcg_gen_ext32u_i64(value, value);
        if (d.rd != 31) tcg_gen_st_i64(value, tcg_env, d.rd * sizeof(uint64_t));
    }
    if (OcProbeIsBranch(decoded[count - 1].kind)) {
        OcTcgEmitBranch(&decoded[count - 1], count);
    } else {
        tcg_gen_ld_i64(value, tcg_env, 32 * sizeof(uint64_t));
        tcg_gen_addi_i64(value, value, count * 4);
        tcg_gen_st_i64(value, tcg_env, 32 * sizeof(uint64_t));
    }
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
