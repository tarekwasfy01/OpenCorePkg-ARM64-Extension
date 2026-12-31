# VMApple EFI smoke checkpoint

The recorded run used X64 CLANGPDB QEMU TCG libraries in an x86-64 EFI
process under OVMF, with Ambrosia 0.1.2, a synthetic GPT disk, 1280 MiB guest
RAM, and a 131072-instruction budget. The test QEMU used 2048 MiB RAM.
The firmware image SHA-256 is
`247af2a0ee079325c749146f15f958973aa97620365ba9457c2aee8dda07a6ef`.

The serial excerpt records two successful BDIF reads and no failures.
The TSC value is hexadecimal and includes runtime initialization and teardown.
It is uncalibrated and is not a macOS performance comparison. The PASS
marker means the diagnostic gate finished. The budget expired while the
firmware was running. No macOS kernel or Recovery desktop was reached.

Generate the synthetic disk with `Tcg/Tests/make-gpt-probe.py`. Set
`OC_AMBROSIA_FIRMWARE`, `OC_AMBROSIA_DISK`, `OC_AMBROSIA_RAM_MIB=1280`,
`OC_AMBROSIA_STEPS=131072`, `OC_EFI_VM_MEMORY=2048`,
`OC_QEMU_TCG_LIBRARY`, `OC_QEMU_RUNTIME_LIBRARY`, `QEMU` and
`QEMU_FIRMWARE_DIR` before running `Tcg/Tests/run-efi.sh`. The two
libraries are built by `Tcg/Qemu/Port/QemuTcgTest.dsc`.
