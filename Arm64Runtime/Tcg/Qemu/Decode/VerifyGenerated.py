#!/usr/bin/env python3
"""Verify the checked-in QEMU decoder and local callback declarations."""
# SPDX-License-Identifier: GPL-2.0-or-later
import subprocess
import sys
import tempfile
import os
from pathlib import Path

HERE = Path(__file__).resolve().parent
UPSTREAM = HERE.parent / "Upstream"


def main():
    with tempfile.TemporaryDirectory(prefix="oc-a64-decode-") as temp:
        output = Path(temp) / "decode-a64.c.inc"
        subprocess.run(
            [sys.executable, "scripts/decodetree.py", "--static-decode=disas_a64",
             "-o", str(output), "target/arm/tcg/a64.decode"],
            cwd=UPSTREAM, env=dict(os.environ, PYTHONHASHSEED="0"), check=True,
        )
        if output.read_bytes() != (HERE / output.name).read_bytes():
            raise SystemExit("QEMU decoder differs from the checked-in output")
    callbacks = subprocess.check_output([sys.executable, str(HERE / "GenerateCallbacks.py")])
    if callbacks != (HERE / "unsupported.c.inc").read_bytes():
        raise SystemExit("Callback declarations differ from the checked-in output")
    print("PASS QEMU A64 generated sources")


if __name__ == "__main__":
    main()
