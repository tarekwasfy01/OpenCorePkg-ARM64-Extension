/*
 * Restrict the existing QEMU A64 decoder to the probe's supported operations.
 * Reject unimplemented opcodes and addressing modes.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ProbeDecode.h"
#include "../../Decode/A64Decode.h"

int OcProbeDecode(unsigned word, OcProbeInstruction *out) {
    OC_A64_DECODED d;
    if (!out || EFI_ERROR(OcA64Decode(word, &d))) return -1;
    if (d.Kind == OcA64Nop) { out->kind = OcProbeNop; return 0; }
    if (d.Kind == OcA64Adr || d.Kind == OcA64Adrp) {
        if (d.Rd < 0 || d.Rd > 31) return -1;
        out->kind = d.Kind == OcA64Adr ? OcProbeAdr : OcProbeAdrp;
        out->rd = d.Rd;
        out->immediate = d.Immediate;
        return 0;
    }
    if (d.Kind == OcA64B || d.Kind == OcA64Bl) {
        out->kind = d.Kind == OcA64B ? OcProbeB : OcProbeBl;
        out->immediate = d.Immediate;
        return 0;
    }
    if (d.Kind == OcA64BCond || d.Kind == OcA64Cb || d.Kind == OcA64Tb ||
        d.Kind == OcA64Br || d.Kind == OcA64Blr || d.Kind == OcA64Ret) {
        if (d.BranchConsistent || d.Rn < 0 || d.Rn > 31) return -1;
        switch (d.Kind) {
        case OcA64BCond: out->kind = OcProbeBCond; break;
        case OcA64Cb: out->kind = OcProbeCb; break;
        case OcA64Tb: out->kind = OcProbeTb; break;
        case OcA64Br: out->kind = OcProbeBr; break;
        case OcA64Blr: out->kind = OcProbeBlr; break;
        default: out->kind = OcProbeRet; break;
        }
        out->rn = d.Rn;
        out->width = d.Width;
        out->condition = d.Auxiliary;
        out->bit = d.Bit;
        out->immediate = d.Immediate;
        return 0;
    }
    if (d.Kind == OcA64Ldp || d.Kind == OcA64Stp) {
        out->kind = d.Kind == OcA64Ldp ? OcProbeLdp : OcProbeStp;
        out->rd = d.Rd; out->rt2 = d.Rt2; out->rn = d.Rn;
        out->width = d.Width; out->writeback = d.Writeback; out->delta = d.PairDelta;
        out->immediate = d.Immediate;
        return 0;
    }
    if (d.Kind == OcA64Ldr || d.Kind == OcA64Str) {
        if (d.Width < 0 || d.Width > 3 || d.Unprivileged ||
            (d.Writeback && d.Rn != 31 && d.Rn == d.Rd) ||
            (d.Sign && (d.Kind != OcA64Ldr || d.Width == 3)) ||
            d.Rd < 0 || d.Rd > 31 || d.Rn < 0 || d.Rn > 31) return -1;
        out->kind = d.Kind == OcA64Ldr ? OcProbeLdr : OcProbeStr;
        out->rd = d.Rd;
        out->rn = d.Rn;
        out->width = d.Width;
        out->reg_offset = d.RegOffset; out->rm = d.Rm;
        out->offset_option = d.OffsetOption; out->offset_shift = d.OffsetShift;
        out->sign = d.Sign;
        out->extend = d.Extend;
        out->immediate = d.PostIndex ? 0 : d.Immediate;
        out->writeback = d.Writeback; out->delta = d.Immediate;
        return 0;
    }
    if (d.Kind == OcA64Ext) {
        out->kind = OcProbeExt; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->shift = d.ShiftAmount; out->shift_type = d.ShiftType;
        out->invert = d.Invert; out->logic_op = d.LogicOp; return 0;
    }
    if (d.Kind == OcA64MulHigh) {
        out->kind = OcProbeMulHigh; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = 64; out->logic_op = d.LogicOp;
        return 0;
    }
    if (d.Kind == OcA64Div) {
        out->kind = OcProbeDiv; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->logic_op = d.LogicOp;
        return 0;
    }
    if (d.Kind == OcA64ShiftVar) {
        out->kind = OcProbeShiftVar; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->logic_op = d.LogicOp;
        return 0;
    }
    if (d.Kind == OcA64Ccmp) {
        out->kind = OcProbeCcmp; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->condition = d.Auxiliary;
        out->invert = d.Invert; out->logic_op = d.LogicOp; out->bit = d.Bit;
        return 0;
    }
    if (d.Kind == OcA64Carry) {
        out->kind = OcProbeCarry; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->invert = d.Invert; out->logic_op = d.LogicOp;
        return 0;
    }
    if (d.Kind == OcA64Madd) {
        out->kind = OcProbeMadd; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->rt2 = d.Rt2; out->width = d.Width;
        out->invert = d.Invert; out->logic_op = d.LogicOp;
        return 0;
    }
    if (d.Kind == OcA64Csel) {
        out->kind = OcProbeCsel; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->condition = d.Auxiliary;
        out->invert = d.Invert; out->delta = d.Bit;
        return 0;
    }
    if (d.Kind == OcA64Bitfield) {
        out->kind = OcProbeBitfield; out->rd = d.Rd; out->rn = d.Rn;
        out->width = d.Width; out->shift = d.ShiftAmount;
        out->delta = d.Bit; out->logic_op = d.LogicOp;
        return 0;
    }
    if (d.Kind == OcA64Logic) {
        out->kind = OcProbeLogic; out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->shift_type = d.ShiftType; out->shift = d.ShiftAmount;
        out->logic_op = d.LogicOp; out->invert = d.Invert;
        out->logic_immediate = d.LogicImmediate; out->mask = d.Mask;
        return 0;
    }
    if (d.Kind == OcA64AddReg || d.Kind == OcA64AddsReg ||
        d.Kind == OcA64SubReg || d.Kind == OcA64SubsReg) {
        out->kind = d.Kind == OcA64AddReg ? OcProbeAddReg :
                    d.Kind == OcA64AddsReg ? OcProbeAddsReg :
                    d.Kind == OcA64SubReg ? OcProbeSubReg : OcProbeSubsReg;
        out->rd = d.Rd; out->rn = d.Rn; out->rm = d.Rm;
        out->width = d.Width; out->shift_type = d.ShiftType;
        out->shift = d.ShiftAmount;
        return 0;
    }
    if ((d.Width != 32 && d.Width != 64) || d.Rd < 0 || d.Rd > 31) return -1;
    switch (d.Kind) {
    case OcA64Movn: out->kind = OcProbeMovn; break;
    case OcA64Movz: out->kind = OcProbeMovz; break;
    case OcA64Movk: out->kind = OcProbeMovk; break;
    case OcA64Add: out->kind = OcProbeAdd; break;
    case OcA64Sub: out->kind = OcProbeSub; break;
    case OcA64Adds: out->kind = OcProbeAdds; break;
    case OcA64Subs: out->kind = OcProbeSubs; break;
    default: return -1;
    }
    /* Immediate arithmetic uses SP for Rn=31 and, without flags, Rd=31.
       Move-wide and flag-setting forms use XZR for Rd=31. */
    if (d.Kind != OcA64Movn && d.Kind != OcA64Movz && d.Kind != OcA64Movk && (d.Rn < 0 || d.Rn > 31)) return -1;
    if ((d.Kind == OcA64Movn || d.Kind == OcA64Movz || d.Kind == OcA64Movk) &&
        (d.Auxiliary < 0 || d.Auxiliary > (d.Width == 64 ? 3 : 1))) return -1;
    out->rd = d.Rd;
    out->rn = d.Rn;
    out->shift = (d.Kind == OcA64Movn || d.Kind == OcA64Movz || d.Kind == OcA64Movk) ? d.Auxiliary * 16 : 0;
    out->width = d.Width;
    out->immediate = d.Immediate;
    return 0;
}
