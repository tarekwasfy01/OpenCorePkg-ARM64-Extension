/*
 * Checked flat-RAM accesses for the EFI probe. This is not a guest MMU.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "tcg/tcg.h"
#include "tcg/tcg-temp-internal.h"
#define TARGET_LONG_BITS 64
#include "tcg/tcg-op.h"
#include "ProbeState.h"
#include "TcgMemory.h"

#define STATE_OFFSET(field) offsetof(OcProbeState, field)

void OcTcgEmitMemory(const OcProbeInstruction *d, unsigned index)
{
    TCGv_i64 address = tcg_temp_new_i64();
    TCGv_i64 limit = tcg_temp_new_i64();
    TCGv_i64 host = tcg_temp_new_i64();
    TCGv_i64 value = tcg_temp_new_i64();
    TCGv_ptr ptr = temp_tcgv_ptr(tcgv_i64_temp(host));
    TCGLabel *fault = gen_new_label(), *done = gen_new_label();
    unsigned bytes = 1u << d->width;

    tcg_gen_ld_i64(address, tcg_env, d->rn * 8);
    if (d->reg_offset) {
        TCGv_i64 offset = tcg_temp_new_i64();
        if (d->rm == 31) tcg_gen_movi_i64(offset, 0);
        else tcg_gen_ld_i64(offset, tcg_env, d->rm * 8);
        if (d->offset_option == 2) tcg_gen_ext32u_i64(offset, offset);
        if (d->offset_option == 6) tcg_gen_ext32s_i64(offset, offset);
        if (d->offset_shift) tcg_gen_shli_i64(offset, offset, d->offset_shift);
        tcg_gen_add_i64(address, address, offset);
    } else {
        tcg_gen_addi_i64(address, address, (int64_t)d->immediate);
    }
    /* A pre-resolved virtual access can supply a span and its guest base. */
    tcg_gen_ld_i64(limit, tcg_env, STATE_OFFSET(address_bias));
    tcg_gen_brcond_i64(TCG_COND_LTU, address, limit, fault);
    tcg_gen_sub_i64(value, address, limit);
    tcg_gen_ld_i64(limit, tcg_env, STATE_OFFSET(ram_size));
    tcg_gen_brcondi_i64(TCG_COND_LTU, limit, bytes, fault);
    tcg_gen_subi_i64(limit, limit, bytes);
    tcg_gen_brcond_i64(TCG_COND_GTU, value, limit, fault);
    tcg_gen_ld_i64(host, tcg_env, STATE_OFFSET(ram));
    tcg_gen_brcondi_i64(TCG_COND_EQ, host, 0, fault);
    tcg_gen_add_i64(host, host, value);
    tcg_gen_brcond_i64(TCG_COND_LTU, host, value, fault);

    if (d->kind == OcProbeLdr) {
        if (d->sign) {
            switch (d->width) {
            case 0: tcg_gen_ld8s_i64(value, ptr, 0); break;
            case 1: tcg_gen_ld16s_i64(value, ptr, 0); break;
            case 2: tcg_gen_ld32s_i64(value, ptr, 0); break;
            default: __builtin_trap();
            }
            if (d->extend) tcg_gen_ext32u_i64(value, value);
        } else {
            switch (d->width) {
            case 0: tcg_gen_ld8u_i64(value, ptr, 0); break;
            case 1: tcg_gen_ld16u_i64(value, ptr, 0); break;
            case 2: tcg_gen_ld32u_i64(value, ptr, 0); break;
            case 3: tcg_gen_ld_i64(value, ptr, 0); break;
            default: __builtin_trap();
            }
        }
        if (d->rd != 31) tcg_gen_st_i64(value, tcg_env, d->rd * 8);
    } else {
        if (d->rd == 31) tcg_gen_movi_i64(value, 0);
        else tcg_gen_ld_i64(value, tcg_env, d->rd * 8);
        switch (d->width) {
        case 0: tcg_gen_st8_i64(value, ptr, 0); break;
        case 1: tcg_gen_st16_i64(value, ptr, 0); break;
        case 2: tcg_gen_st32_i64(value, ptr, 0); break;
        case 3: tcg_gen_st_i64(value, ptr, 0); break;
        default: __builtin_trap();
        }
    }
    tcg_gen_br(done);
    gen_set_label(fault);
    tcg_gen_st_i64(address, tcg_env, STATE_OFFSET(fault_address));
    tcg_gen_movi_i64(value, 1);
    tcg_gen_st_i64(value, tcg_env, STATE_OFFSET(fault));
    tcg_gen_ld_i64(value, tcg_env, STATE_OFFSET(pc));
    tcg_gen_addi_i64(value, value, (int64_t)index * 4);
    tcg_gen_st_i64(value, tcg_env, STATE_OFFSET(pc));
    tcg_gen_exit_tb(NULL, 0);
    gen_set_label(done);

    tcg_temp_free_i64(value);
    tcg_temp_free_i64(host);
    tcg_temp_free_i64(limit);
    tcg_temp_free_i64(address);
}

/* The runtime checks the entire pair span before entering this block. */
void OcTcgEmitPair(const OcProbeInstruction *d)
{
    TCGv_ptr ptr = tcg_temp_new_ptr();
    TCGv_i64 value = tcg_temp_new_i64();
    tcg_gen_ld_ptr(ptr, tcg_env, STATE_OFFSET(ram));
    unsigned bytes = 1u << d->width;
    for (unsigned i = 0; i < 2; ++i) {
        unsigned reg = i ? d->rt2 : d->rd;
        if (d->kind == OcProbeLdp) {
            if (reg == 31) continue;
            if (bytes == 8) tcg_gen_ld_i64(value, ptr, i*bytes);
            else tcg_gen_ld32u_i64(value, ptr, i*bytes);
            tcg_gen_st_i64(value, tcg_env, reg*8);
        } else {
            if (reg == 31) tcg_gen_movi_i64(value, 0);
            else tcg_gen_ld_i64(value, tcg_env, reg*8);
            if (bytes == 8) tcg_gen_st_i64(value, ptr, i*bytes);
            else tcg_gen_st32_i64(value, ptr, i*bytes);
        }
    }
    if (d->writeback) {
        tcg_gen_ld_i64(value, tcg_env, d->rn*8);
        tcg_gen_addi_i64(value, value, d->delta);
        tcg_gen_st_i64(value, tcg_env, d->rn*8);
    }
    tcg_temp_free_i64(value);
    tcg_temp_free_ptr(ptr);
}
