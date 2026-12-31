#!/usr/bin/env python3
"""Generate a temporary EFI test fixture from the pinned public Ambrosia release."""
import hashlib
from pathlib import Path
import sys

image = Path(sys.argv[1]).read_bytes()
expected = "247af2a0ee079325c749146f15f958973aa97620365ba9457c2aee8dda07a6ef"
if hashlib.sha256(image).hexdigest() != expected or len(image) > 1024 * 1024:
    raise SystemExit("Expected the pinned Ambrosia 0.1.2 firmware image")
Path(sys.argv[2]).write_text(
    "static const unsigned char mAmbrosia[] = {" +
    ",".join(str(byte) for byte in image) + "};\n"
)
