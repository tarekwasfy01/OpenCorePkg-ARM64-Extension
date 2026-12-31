"""Generate a small ARM64 PE fixture using the loader test's PE layout."""
from pathlib import Path
import runpy
import struct
import sys

fixture = runpy.run_path(str(Path(__file__).resolve().parents[2] / "Loader/Tests/TestPeImage.py"))["fixture"]()
# MOVZ X0, #42; RET
struct.pack_into("<II", fixture, 0x200, 0xd2800540, 0xd65f03c0)
Path(sys.argv[1]).write_text("static const unsigned char mRunnerFixture[] = {" +
                            ",".join(str(b) for b in fixture) + "};\n")
