# QEMU source and license manifest

## Pinned source

- Project: QEMU
- Release: `v11.2.0`
- Local source tree: `../qemu-11.2.0`
- Archive: `../downloads/qemu-11.2.0.tar.xz`
- SHA-256: `baae6eac4a6dbeffaff194e23f0fe7f72514480071bb2d0f0e9b70c3b4aaded5`
- The local source is an extracted release archive, not a Git checkout; there
  is no local commit hash to report.

This manifest records the initial candidate closure and licenses observed
in each candidate's own header. Actual imports are listed separately below. The exact source list will be narrowed as each file is actually
adapted; generated decoders and all indirect dependencies still need their own
entries before code is imported.

## TCG code-generation probe

The unmodified QEMU TCG sources and their header closure are imported under
`Qemu/Upstream`. The exact files and hashes are recorded in
`Qemu/Port/UPSTREAM.sha256`. The freestanding compatibility headers and
single-vCPU EFI test host live under `Qemu/Port`. The probe executes
QEMU-generated x64 code in OVMF and checks 40 standalone QEMU reference
cases. It is not the OpenCore runtime backend. See `Qemu/Port/README.md`
for reproduction and limitations.

## Original candidate first-block closure

| QEMU path | Observed file license | Intended role | State |
| --- | --- | --- | --- |
| `target/arm/tcg/translate-a64.c` | LGPL-2.1-or-later | A64 instruction-to-TCG translation | Candidate; not copied |
| `target/arm/tcg/translate-a64.h` | LGPL-2.1-or-later | A64 translator declarations | Candidate; not copied |
| `target/arm/tcg/translate.c` | LGPL-2.1-or-later | Common ARM translation context/helpers | Candidate; not copied |
| `target/arm/tcg/translate.h` | Per-file header to verify before use | Shared ARM translation declarations | Audit required |
| `target/arm/tcg/cpu64.c` | GPL-2.0-or-later | AArch64 CPU/translation setup | Candidate; not copied |
| `target/arm/cpu.c` | GPL-2.0-or-later | ARM CPU state and reset/model support | Candidate; not copied |
| `target/arm/cpu.h` | Per-file header to verify before use | ARM CPU state definitions | Audit required |
| `include/exec/translator.h` | GPL-2.0-or-later | Generic translator block contract | Candidate; not copied |
| `accel/tcg/translator.c` | GPL-2.0-or-later | Generic translator loop | Candidate; not copied |
| `accel/tcg/cpu-exec.c` | LGPL-2.1-or-later | CPU/TB execution loop | Candidate; not copied |
| `accel/tcg/cpu-exec-common.c` | LGPL-2.1-or-later | Shared execution support | Candidate; not copied |
| `accel/tcg/translate-all.c` | LGPL-2.1-or-later | Translation block/code-cache support | Candidate; not copied |
| `tcg/tcg.c`, `tcg/tcg-op.c`, `tcg/tcg-common.c`, `tcg/optimize.c`, `tcg/region.c` | MIT-style license in each file | TCG IR, optimization, regions and code generation | Imported for EFI probe except region.c |
| `tcg/x86_64/tcg-target.c.inc` | MIT-style license | Native x86-64 JIT backend | Imported |
| `include/tcg/tcg.h` | MIT-style license | TCG public/internal types | Candidate; not copied |
| Generated `a64.decode` output | LGPL-2.1-or-later input and generator | Decode dispatch for A64 instructions | Generated and compiled in EFI; selected callbacks only |

This is not yet a complete transitive dependency manifest. QEMU's ARM target
build lists additional CPU helpers and generated decode files. Every included
header/source file must be added with its own license and notice before the
first import commit.

## Runtime adapter boundary

The OpenCore-side ABI is in `Arm64TcgRuntime.h`. The planned adapter owns the
opaque runtime and TCG context, while OpenCore supplies caller-owned bounded
RAM and JIT pages. No guest value is treated as an EFI host pointer. The first
test is one CPU and one bounded block; MMU, MMIO, timers, interrupts, and
machine devices are later stages.

## Required notices

When QEMU source is imported, preserve the original copyright/license header
in each source file, include QEMU's applicable license texts and notices in
the separate runtime module, and update this table with the exact source
revision, hash, and adaptation notes. Do not infer the license of one file
from another file in the same directory.

## EFI host CPU detection

| Upstream path in QEMU 11.2.0 | Local path under `Tcg/Qemu/` | License and changes |
| --- | --- | --- |
| `util/cpuinfo-i386.c` | `CpuInfo.c` | GPL-2.0-or-later. Drop the hosted OS header and constructor. Call explicitly from EFI. Correct the extended CPUID leaf range check. |
| `host/include/x86_64/host/cpuinfo.h` | `host/cpuinfo.h` | GPL-2.0-or-later. Document explicit initialization. |
| `include/qemu/cpuid.h` | `qemu/cpuid.h` | GPL-2.0-or-later. Provide freestanding CPUID helpers for XCODE5 and use standard-compatible inline assembly spelling. |
| `COPYING` | `COPYING` | GPL version 2 license text copied verbatim. |

The source comes from the pinned local release archive above. The X64 EFI
library builds the detector and the OVMF fixture calls it directly. The
QEMU emitter can use this mask to select host instructions once it is linked.

## A64 decoder

The QEMU 11.2.0 `scripts/decodetree.py` and
`target/arm/tcg/a64.decode` inputs are copied verbatim under
`Tcg/Qemu/Upstream/`. Their SHA-256 hashes are respectively
`99c1868fc295af392006fc902bbac3d4f7392ffbccfda300bab050588ae4c51f` and
`752c95108544a4a4582efa318b1aae0418ad16aeb2f27cb9877c4849501013fc`.
The generated decoder is compiled by the EFI library. The adapter exposes
selected decoded fields and returns unsupported for unmapped patterns.
It does not translate or execute instructions. See
[`Qemu/Decode/README.md`](Qemu/Decode/README.md) for reproduction and
license details.

## x86 scalar emitter

The unmodified QEMU 11.2.0 `tcg/x86_64/tcg-target.c.inc` is under
`Tcg/Qemu/Upstream/tcg/x86_64/`. It carries its MIT license and copyright
notice. The source hash and extraction procedure are recorded in
[`Qemu/Emitter/README.md`](Qemu/Emitter/README.md). Selected emitter
primitives are compiled in EFI. The local adapter lowers a limited A64
subset directly and does not implement the QEMU TCG IR pipeline.
