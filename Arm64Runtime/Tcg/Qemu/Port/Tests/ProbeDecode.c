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
    if (d.Kind == OcA64Ldr || d.Kind == OcA64Str) {
        if (d.Width < 0 || d.Width > 3 || d.Writeback || d.Unprivileged ||
            (d.Sign && (d.Kind != OcA64Ldr || d.Width == 3)) ||
            d.Rd < 0 || d.Rd > 31 || d.Rn < 0 || d.Rn > 31) return -1;
        out->kind = d.Kind == OcA64Ldr ? OcProbeLdr : OcProbeStr;
        out->rd = d.Rd;
        out->rn = d.Rn;
        out->width = d.Width;
        out->sign = d.Sign;
        out->extend = d.Extend;
        out->immediate = d.Immediate;
        return 0;
    }
    if ((d.Width != 32 && d.Width != 64) || d.Rd < 0 || d.Rd > 31) return -1;
    switch (d.Kind) {
    case OcA64Movz: out->kind = OcProbeMovz; break;
    case OcA64Movk: out->kind = OcProbeMovk; break;
    case OcA64Add: out->kind = OcProbeAdd; break;
    case OcA64Sub: out->kind = OcProbeSub; break;
    case OcA64Adds: out->kind = OcProbeAdds; break;
    case OcA64Subs: out->kind = OcProbeSubs; break;
    default: return -1;
    }
    if (d.Rd == 31 && d.Kind != OcA64Adds && d.Kind != OcA64Subs) return -1;
    if (d.Kind != OcA64Movz && d.Kind != OcA64Movk && (d.Rn < 0 || d.Rn >= 31)) return -1;
    if ((d.Kind == OcA64Movz || d.Kind == OcA64Movk) &&
        (d.Auxiliary < 0 || d.Auxiliary > (d.Width == 64 ? 3 : 1))) return -1;
    out->rd = d.Rd;
    out->rn = d.Rn;
    out->shift = (d.Kind == OcA64Movz || d.Kind == OcA64Movk) ? d.Auxiliary * 16 : 0;
    out->width = d.Width;
    out->immediate = d.Immediate;
    return 0;
}
