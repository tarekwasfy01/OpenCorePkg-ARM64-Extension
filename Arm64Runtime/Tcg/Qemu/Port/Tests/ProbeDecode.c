/*
 * Restrict the existing QEMU A64 decoder to the probe's supported operations.
 * SP/ZR operands and unimplemented opcodes are rejected except discarded
 * flag-setting destinations.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ProbeDecode.h"
#include "../../Decode/A64Decode.h"

int OcProbeDecode(unsigned word, OcProbeInstruction *out) {
    OC_A64_DECODED d;
    if (!out || EFI_ERROR(OcA64Decode(word, &d))) return -1;
    if (d.Kind == OcA64Nop) { out->kind = OcProbeNop; return 0; }
    if (d.Kind == OcA64B || d.Kind == OcA64Bl) {
        out->kind = d.Kind == OcA64B ? OcProbeB : OcProbeBl;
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
