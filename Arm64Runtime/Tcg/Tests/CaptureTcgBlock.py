"""Produce a C fixture from the audited blocks of the QEMU CPU probe."""
# SPDX-License-Identifier: GPL-2.0-or-later

from hashlib import sha256
from pathlib import Path
import re
import sys


def extract_code(section, expected_digest):
    data = bytes.fromhex("".join(re.findall(r"^OBJD-H: ([0-9a-f]+)$", section, re.M)))
    if sha256(data).hexdigest() != expected_digest:
        raise SystemExit("TCG output differs from the audited fixture")
    return data


def declaration(name, data):
    return (
        f"STATIC CONST UINT8 {name}[] = {{\n"
        + "".join(
            "  " + ", ".join(f"0x{value:02x}" for value in data[index:index + 12]) + ",\n"
            for index in range(0, len(data), 12)
        )
        + "};\n"
    )


def check_position(section, guest_bytes, prologue_address, expected_offset):
    if f"OBJD-T: {guest_bytes}\n" not in section:
        raise SystemExit("Unexpected guest instruction sequence")
    block_address = re.search(r"^0x([0-9a-f]+):", section.split("OUT:", 1)[1], re.M)
    if int(block_address[1], 16) - prologue_address != expected_offset:
        raise SystemExit("Unexpected distance from QEMU prologue to block")


def main():
    sections = Path(sys.argv[1]).read_text().split("----------------")
    prologue, block, memory_block = sections[0], sections[1], sections[5]
    address_match = re.search(r"^0x([0-9a-f]+):", prologue, re.M)
    prologue_address = int(address_match[1], 16)
    check_position(block, "02008092420400b101020054", prologue_address, 0x100)
    check_position(
        memory_block, "24051010830000f9850040f97f0005eba1000054", prologue_address, 0x640,
    )
    entry = extract_code(
        prologue, "fd8ece914fc29c8fd5e9d0a39f408d15749339a93ed1c3d2a13de5f34d8d7fe6",
    )
    # OVMF does not enable OSXSAVE. The audited scalar block uses no AVX.
    # Preserve the epilogue offset while omitting its vzeroupper instruction.
    entry = entry[:0x1f] + bytes.fromhex("909090") + entry[0x22:]
    print(declaration("mQemuPrologue", entry))
    print(declaration("mQemuBlock", extract_code(
        block, "1a45210d22bafc6d1d62aa03c32fd50dd01cba0295224a9e2b36f61311879219",
    )))

    memory = bytearray(extract_code(
        memory_block, "12ac5bb8d6c6fb28285313f9c8441b200c1e2a65e87d333441a1ad7f98149885",
    ))
    # The captured slow paths call helper addresses in the macOS binary.
    # Route a miss to the prologue's zero-result return at offset 0x16.
    for site in (0x11c, 0x13b):
        distance = 0x16 - (0x640 + site + 5)
        memory[site:site + 5] = b"\xe9" + distance.to_bytes(4, "little", signed=True)
    print(declaration("mQemuMemoryBlock", memory))


if __name__ == "__main__":
    main()
