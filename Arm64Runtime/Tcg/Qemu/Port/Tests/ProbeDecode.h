/*
 * Portable boundary between the EDK II decoder and the QEMU TCG probe.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_PROBE_DECODE_H
#define OC_PROBE_DECODE_H
enum { OcProbeMovz, OcProbeMovk, OcProbeAdd, OcProbeSub, OcProbeNop, OcProbeB, OcProbeBl, OcProbeAdds, OcProbeSubs };
typedef struct {
    unsigned kind, rd, rn, shift, width;
    int immediate;
} OcProbeInstruction;
int OcProbeDecode(unsigned word, OcProbeInstruction *out);
#endif
