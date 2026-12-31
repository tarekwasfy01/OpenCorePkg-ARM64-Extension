/*
 * Portable boundary between the EDK II decoder and the QEMU TCG probe.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_PROBE_DECODE_H
#define OC_PROBE_DECODE_H
enum { OcProbeMovz, OcProbeMovk, OcProbeAdd, OcProbeSub, OcProbeNop, OcProbeB, OcProbeBl, OcProbeAdds, OcProbeSubs, OcProbeLdr, OcProbeStr,
       OcProbeBCond, OcProbeCb, OcProbeTb, OcProbeBr, OcProbeBlr, OcProbeRet, OcProbeAdr, OcProbeAdrp, OcProbeAddReg, OcProbeAddsReg, OcProbeSubReg, OcProbeSubsReg, OcProbeLdp, OcProbeStp, OcProbeLogic, OcProbeBitfield, OcProbeCsel, OcProbeMovn, OcProbeMadd, OcProbeCarry, OcProbeCcmp, OcProbeShiftVar, OcProbeDiv, OcProbeMulHigh, OcProbeExt };
typedef struct {
    unsigned kind, rd, rn, shift, width, sign, extend, condition, bit, rm, shift_type, rt2, writeback, logic_op, invert;
    unsigned reg_offset, offset_option, offset_shift;
    unsigned logic_immediate;
    unsigned long long mask;
    int delta;
    int immediate;
} OcProbeInstruction;
static inline int OcProbeIsBranch(unsigned kind) {
    return kind == OcProbeB || kind == OcProbeBl || kind == OcProbeBCond ||
           kind == OcProbeCb || kind == OcProbeTb || kind == OcProbeBr ||
           kind == OcProbeBlr || kind == OcProbeRet;
}
int OcProbeDecode(unsigned word, OcProbeInstruction *out);
#endif
