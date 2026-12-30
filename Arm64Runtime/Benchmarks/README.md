# OpenCore ARM64 runtime benchmarks

## Run the smoke matrix

From the local OpenCore checkout:

```sh
python3 Arm64Runtime/Benchmarks/benchmark-smoke.py \
  --harness-root ../arm64-extension --runs 5 --warmups 1
```

The harness starts fresh QEMU VMs and records JSON plus CSV under `results/`.
It stores each measured run and reports minimum, median, nearest-rank p95,
maximum, and sample standard deviation. Host timing uses a monotonic clock.
The serial log is polled every 5 ms, so intervals below 10 ms are below the
useful timing resolution.

This command depends on the sibling `arm64-extension` checkout, its built
`OpenCore-patched.efi`, OVMF files and the QEMU binaries under `../qemu-build`.
Those are not tracked in this repository. A clean OpenCore clone cannot run
this benchmark until the harness is brought into the extension or documented
as a separate pinned test dependency.

## What the cases mean

| Case | What it measures | What it does not measure |
| --- | --- | --- |
| `provider_handoff` | QEMU x86-64 start to OpenCore picker; picker to the runtime test provider's completion; full script time; then a separate ARM64 QEMU EFI boot | ARM64 execution inside OpenCore or macOS speed |
| `provider_absent` | QEMU x86-64 start to picker when no runtime provider is loaded | CPU-emulation cost |
| `policy_denied` | Startup and policy-check path when firmware state denies the ARM64 route | An ARM64 boot attempt |

The current provider verifies an ARM64 PE/COFF file, stages its bytes in guest
RAM, checks a checksum, and executes a small **native x86-64** code page. It
does not execute ARM64 instructions. The `separate_qemu_arm64_guest_total_ms`
field is explicitly a second process and a different VM boot path. Do not
subtract it from the OpenCore times and call the result an ARM64 translation
overhead.

## Equal-workload x86-64 versus ARM64 reference

Run the same freestanding EFI source compiled for each ISA:

```sh
python3 Arm64Runtime/Benchmarks/benchmark-cpu-isa.py \
  --harness-root ../arm64-extension --runs 5 --warmups 1
```

It emits serial markers around a 30-million-iteration integer recurrence, a
12-million-iteration data-dependent branch loop, 20 million scalar floating
point iterations, 96 MiB of sequential memory reads plus writes, and 8 million
dependent pointer loads over a 4 MiB working set. The harness measures between
markers, excluding QEMU and UEFI startup from those workload phase timings.
QEMU startup is reported separately. Both guests use the same local QEMU build
and TCG, the same host, `clang -O2`, 256 MiB guest RAM, and one EFI CPU.
x86-64 is the same-ISA guest path; ARM64 is cross-ISA TCG.

`results/cpu-isa-smoke-20261230T185710Z.json` and its CSV contain eight measured
runs per architecture after two warmups, with architecture order alternating.
Medians, nearest-rank p95, and sample standard deviation:

| Metric | x86-64 TCG median / p95 / SD | ARM64 TCG median / p95 / SD | ARM64 ÷ x86-64 median |
| --- | ---: | ---: | ---: |
| QEMU start to EFI workload start | 1910.21 / 2074.23 / 77.76 ms | 6135.63 / 6274.78 / 61.27 ms | 3.21× startup path |
| Integer recurrence, 30M iterations | 13.38 / 15.30 / 1.17 ms | 69.20 / 78.50 / 4.28 ms | 5.17× slower |
| Data-dependent branches, 12M iterations | 19.44 / 23.31 / 1.55 ms | 37.36 / 40.21 / 1.37 ms | 1.92× slower |
| Scalar floating point, 20M iterations | 571.16 / 584.16 / 8.27 ms | 472.74 / 491.80 / 9.66 ms | 0.83× elapsed time |
| 96 MiB sequential reads plus writes | 37.86 / 40.44 / 1.36 ms | 33.13 / 41.64 / 3.63 ms | 0.88× elapsed time |
| 8M dependent pointer loads | 270.52 / 324.73 / 27.66 ms | 318.65 / 475.75 / 89.93 ms | 1.18× slower |
| All five workload phases | 912.84 / 973.21 / 31.68 ms | 944.73 / 1088.79 / 92.24 ms | 1.03× slower |

The geometric mean of the five per-phase median time ratios (ARM64 ÷ x86-64)
is **1.53×**. This composite weights each phase equally; the all-phases elapsed
time instead weights phases by their duration and is 1.03×. They answer
different questions, so both are reported. Rates from medians are about 2.24B
versus 0.43B arithmetic iterations/s, 0.62B versus 0.32B branch iterations/s,
35.0M versus 42.3M floating-point loop iterations/s, 2536 versus 2898 MiB/s,
and 29.6M versus 25.1M dependent loads/s. These are source-level operation
rates, not retired instruction counts. The apparent ARM64 advantage in two
phases is specific to these QEMU builds, code generation, memory model, and
small sample; it is not evidence that ARM64 TCG is generally faster.

The startup path includes different QEMU machine and firmware work (`q35` with
OVMF for x86-64, `virt` with AArch64 EDK2 for ARM64), so its 3.21× ratio is not
CPU translation overhead. The workload numbers are the closer CPU comparison,
but they still include UEFI guest code generation choices and host polling
uncertainty. The serial log is polled every 1 ms; phase intervals below 2 ms
are not useful.

This reference is not bare-metal x86 and does not execute through OpenCore.
Both sides run in QEMU TCG. It does not include macOS, graphics, storage,
HackintARM devices or security-chip behavior. The final performance study
needs the same workload through the real in-process OpenCore runtime and on a
native x86-64 environment, with boot, CPU, memory, storage and graphics results
kept separate.

## First recorded run set

`results/opencore-smoke-20261230T172907Z.json` contains five measured runs
per case after one warm-up per case. On this host:

| Metric | Median | p95 |
| --- | ---: | ---: |
| Provider case: x86-64 QEMU start to OpenCore picker | 2937.81 ms | 3045.21 ms |
| Provider case: picker to runtime handoff marker | 54.50 ms | 70.78 ms |
| Provider case: full script including separate ARM64 QEMU guest | 10065.68 ms | 10182.74 ms |
| Separate QEMU ARM64 EFI guest full boot | 6425.83 ms | 6462.30 ms |
| No-provider case: x86-64 QEMU start to picker | 3156.11 ms | 3972.35 ms |
| Secure-policy-denied case: x86-64 QEMU start to policy marker | 3163.51 ms | 3625.09 ms |

These are harness smoke-test wall times, not processor throughput. The no-
provider and provider cases share the strict NX firmware but still show large
boot-time variation; one must not interpret the apparent difference as a
negative provider cost. More repetitions and a lower-noise host are needed to
estimate small picker-path overhead.

## Current fork build validation

The OpenCore fork branch was built with the full XCODE5 DEBUG package target
(`OpenCorePkg.dsc`, X64) on 2026-12-30. `Docs/Sample.plist` and
`Docs/SampleCustom.plist` passed `plutil -lint`. Host unit checks passed for
the ARM64 PE/COFF classifier (8 cases) and Secure Boot policy helper (6 cases).
The current EFI then passed these picker VM cases with the local QEMU TCG
harness:

| Case | Result | Recorded timing |
| --- | --- | ---: |
| Runtime provider absent | `BOOTAA64.EFI` not advertised | 3112.17 ms start to picker |
| Firmware Secure Boot state unavailable | Auto dispatch withheld | 3239.78 ms start to policy decision |

Raw observations are in `results/opencore-picker-no-provider-20261230T2020Z.json`
and `results/opencore-picker-policy-denied-20261230T2020Z.json`. This local
firmware does not expose a valid `SecureBoot=0` variable, so it cannot validate
the positive Auto-provider route. A separate attempted positive run was
correctly withheld by the policy guard. These timings are one smoke sample per
case, not comparative performance measurements. The picker harness's ARM64
guest is a separate QEMU process and does not demonstrate ARM64 instruction
execution inside OpenCore.

## Established benchmark references and limits

I checked [Embench 1.0](https://github.com/embench/embench-iot),
[CoreMark](https://github.com/eembc/coremark), the [QEMU TCG tests](https://www.qemu.org/2018/06/21/tcg-testing/),
and the [Phoronix Test Suite](https://github.com/phoronix-test-suite/phoronix-test-suite).
They cover different layers and cannot all be transplanted into this EFI
runtime as-is:

- Embench has a GPL-3.0 suite license and explicitly says simulated execution
  performance is meaningful only on strictly cycle-accurate simulators. QEMU
  TCG is not cycle-accurate, so its score would misstate this experiment. A
  pinned Embench 1.0 checkout (`0466a18e4f6b47e19598d7c6ba72916d54b68f65`) is
  kept only in the separate local `arm64-extension/third_party` research tree;
  its source is not copied into OpenCorePkg.
- CoreMark is available under an open-source license with a separate EEMBC
  acceptable-use and trademark agreement. It is not included or modified here.
  A later CoreMark result needs an explicitly reviewed, compliant port and
  must not be presented as an official score unless its rules are met.
- QEMU's TCG suite is useful for correctness and architecture coverage, not as
  a CPU performance score.
- Phoronix Test Suite profiles target operating-system workloads. They become
  useful only after a guest OS reaches a repeatable, usable boot.

The current EFI kernels therefore remain explicitly labeled project
microbenchmarks. Their fixed source, compiler flags, operation counts, warmups,
raw observations, host and QEMU metadata, medians, p95, maxima and standard
deviation are recorded. The next comparison should report per-kernel ratios and
their geometric mean as a project summary, clearly separate from any named
standard benchmark score.

## Comparison plan after real ARM64 execution exists

To estimate CPU translation cost, add a fixed, architecture-neutral EFI
workload compiled for x86-64 and AArch64: integer arithmetic, dependent
branches, loads/stores, and vector arithmetic, with deterministic results and
reported operation counts. Run each workload repeatedly under the same QEMU
host build, firmware, memory size, and CPU count. For the later OpenCore
comparison, run the ARM64 image through the in-process provider and the x86-64
counterpart through the ordinary OpenCore loader. Record boot phases and
workload throughput separately. Keep QEMU device emulation, passthrough, and
HackintARM platform devices as separate test dimensions.

Do not compare against Nullmoth, Hao, Anathema, or a native macOS host until
the same workload, host, guest image, and measurement procedure can be run on
each system. No such apples-to-apples result exists yet.
