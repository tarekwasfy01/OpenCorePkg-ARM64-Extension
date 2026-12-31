# Kext AOT probe translator

This directory contains the freestanding AArch64 QEMU translator used to
validate the OpenCore ARM64e handoff. It consumes thin x86_64 Mach-O objects
from a bounded input profile and emits an ARM64e Mach-O object before the
kernel loader starts.

The current instruction profiles are

- `mov eax, edi; and eax, imm32; ret`
- `xor eax, eax; ret`
- `mov eax, imm32; ret`
- the linked `jmp _memcmp` probe with one external x86 branch relocation

Unsupported instructions, imports, and relocations are rejected. The bundled
`test.py` runs ten QEMU cases covering accepted and rejected inputs.

`cfg_inventory.py` disassembles a full x86_64 KEXTBUNDLE with LLVM and records
function entries, basic-block starts, direct edges, calls, returns and
indirect branches. It is the first analysis stage for full CFG translation.

The decoder is Fadec, included at the pinned revision used by the project.
This probe is a translation test component and does not claim support for
arbitrary XNU or IOKit kernel extensions.
