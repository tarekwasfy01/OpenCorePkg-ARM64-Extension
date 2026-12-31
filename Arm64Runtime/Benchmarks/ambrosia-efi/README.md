# Ambrosia EFI diagnostic, synthetic GPT

Three runs on an x86-64 host under QEMU x86 TCG and OVMF, using the
OpenCore ARM64 runtime. The guest disk contained only the GPT signature
at LBA 1 and failed header validation. No macOS kernel was loaded.

The firmware SHA-256 was
`247af2a0ee079325c749146f15f958973aa97620365ba9457c2aee8dda07a6ef`.
The 1 MiB synthetic disk SHA-256 was
`0e7d87b4ac91353406d5e0d388cb0e1ea74ecf020240bae1bfc5e1531ab12416`.
The run used 64 MiB guest RAM, 512 MiB VM RAM, and a 65536 instruction limit.
The source was based on commit 9a9a0d9 with the block stepping changes
in this commit. The guest stopped after 19681 instructions in every run.

The JSON contains raw TSC ticks, translation counts, cache hits and full
harness wall time. Wall time includes compilation and VM startup. TSC ticks
include EFI and emulator overhead. No TSC frequency calibration or native
macOS baseline was available, so these numbers do not establish a slowdown.

Run `measure-ambrosia.py --runs 3 --output results.json` with the environment
documented in `../../Tcg/Tests/AmbrosiaSmoke.md`. A reproducible synthetic
disk can be created by truncating a file to 1 MiB and writing `EFI PART`
at byte 512. The disk is intentionally invalid.
