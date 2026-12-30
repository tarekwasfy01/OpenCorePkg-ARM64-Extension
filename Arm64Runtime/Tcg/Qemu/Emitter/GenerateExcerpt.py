#!/usr/bin/env python3
"""Extract the scalar x86 emitter primitives from the pinned QEMU source."""
# SPDX-License-Identifier: GPL-2.0-or-later
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent / "Upstream/tcg/x86_64/tcg-target.c.inc"


def function(source, name):
    match = re.search(r"^static (?:inline )?(?:void|bool) " + name + r"\(", source, re.M)
    if not match:
        raise ValueError(f"Missing function {name}")
    start = match.start()
    opening = source.index("{", match.end())
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    source = SOURCE.read_text()
    print(source[:source.index("*/") + 2])
    print("/* Extracted by GenerateExcerpt.py; see the full upstream source for context. */")
    names = {
        "LOWREGMASK", "REGOR0", "P_EXT", "P_EXT38", "P_DATA16", "P_VEXW", "P_REXW",
        "P_REXB_R", "P_REXB_RM", "P_GS", "P_EXT3A", "P_SIMDF3", "P_SIMDF2",
        "OPC_MOVL_Iv", "OPC_MOVL_EvIz", "OPC_MOVL_GvEv", "OPC_ARITH_GvEv",
        "OPC_LEA", "OPC_RET", "OPC_MOVL_EvGv", "ARITH_ADD", "ARITH_SUB",
        "ARITH_XOR", "ARITH_AND", "ARITH_OR",
        "OPC_SETCC", "OPC_MOVZBL", "OPC_SHIFT_1", "OPC_SHIFT_Ib",
        "JCC_JO", "JCC_JB", "JCC_JAE", "JCC_JE", "JCC_JNE", "JCC_JS",
        "SHIFT_SHL", "SHIFT_SHR", "OPC_CMOVCC",
        "OPC_MOVB_EvGv", "OPC_MOVZBL", "OPC_MOVZWL", "OPC_MOVSBL",
        "OPC_MOVSWL", "OPC_MOVSLQ",
    }
    for line in source.splitlines():
        match = re.match(r"#define\s+(\w+)", line)
        if match and match[1] in names:
            print(line)
    for name in ("tcg_out_opc", "tcg_out_modrm", "tcg_out_sib_offset",
                 "tcg_out_modrm_sib_offset", "tcg_out_modrm_offset",
                 "tgen_arithr", "tcg_out_movi_int", "tcg_out_shifti", "tcg_out_ext8u"):
        print("\n" + function(source, name))


if __name__ == "__main__":
    main()
