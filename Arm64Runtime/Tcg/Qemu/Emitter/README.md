# Scalar EFI emission prototype

The adapter uses QEMU 11.2.0 x86 emitter primitives to generate x64 code
inside an EFI process. It currently lowers a limited set of decoded A64
instructions directly. QEMU's TCG IR, register allocator, translation loop,
helpers and system emulation are not connected. This is not a general TCG
backend or a macOS boot provider.

Supported instructions are ADD/SUB immediate with or without flags, MOVZ/MOVK,
NOP, B/BL, BR/BLR/RET, B.cond, CBZ/CBNZ, TBZ/TBNZ and LDR/STR immediate forms without
writeback or unprivileged access. Memory instructions run separately after
the runtime validates the flat RAM span. Each invocation recompiles the
block, so modifications to guest code are observed on the next invocation.
The prototype has no MMU, exception delivery, privilege model or interrupts.
Its allocation and page-permission operations require active EFI boot services.

## Source provenance

`../Upstream/tcg/x86_64/tcg-target.c.inc` is the unmodified QEMU 11.2.0
source, under the MIT license in its header. Its SHA-256 is
`6e881d4a0bffa5076e50ed9ed55d12e8f75fbd74b6299dda9073b34b013c9238`.
`x64-scalar.c.inc` extracts selected functions and constants verbatim.
The EFI output primitives and A64-to-emitter lowering are local adapter code.

Verify the extraction from the OpenCorePkg root.

```sh
python3 Arm64Runtime/Tcg/Qemu/Emitter/GenerateExcerpt.py | \
  diff -u Arm64Runtime/Tcg/Qemu/Emitter/x64-scalar.c.inc -
```

## Reference tests

The EFI test compares 40 eight-instruction arithmetic/move blocks, including NZCV updates, and all 256
NZCV/condition combinations with results executed by standalone QEMU TCG.
It separately checks branch targets, RAM
loads/stores of 8, 16, 32 and 64 bits, signed loads, out-of-range accesses, instruction limits and code changes.
The reference fixture can be regenerated with a local QEMU AArch64 binary,
Clang and Zig's LLD:

```sh
python3 Arm64Runtime/Tcg/Tests/GenerateQemuReference.py \
  --qemu /path/to/qemu-system-aarch64 --zig /path/to/zig \
  --output /tmp/QemuReference.inc
diff -u Arm64Runtime/Tcg/Tests/QemuReference.inc /tmp/QemuReference.inc
Arm64Runtime/Tcg/Tests/run-efi.sh
```
