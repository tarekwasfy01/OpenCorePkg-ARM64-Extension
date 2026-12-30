# OpenCore ARM64 runtime benchmarks

## Run the picker smoke matrix

From the local OpenCore checkout:

```sh
python3 Arm64Runtime/Benchmarks/benchmark-smoke.py \
  --harness-root ../arm64-extension --runs 10 --warmups 2
```

The harness starts fresh QEMU VMs, interleaves cases using a recorded random
seed, and writes JSON, CSV, per-run metrics, and serial logs under `results/`.
Each case reports pass/fail counts plus minimum, mean, median, nearest-rank
p95, maximum, sample standard deviation, and coefficient of variation. Host
timing uses a monotonic clock. The serial log is polled every 5 ms, so small
differences near that interval are not reliable.

The default EFI is the current XCODE5 DEBUG X64 build at
`UDK/Build/OpenCorePkg/DEBUG_XCODE5/X64/OpenCore.efi`. Use `--opencore PATH` to
measure another build. The harness still depends on the sibling
`arm64-extension` test fixture and QEMU/OVMF files, which are not tracked in
this repository. `--help` lists case selection, seed, timeout, and path options.

## What the cases mean

| Case | What it measures | What it does not measure |
| --- | --- | --- |
| `provider_absent` | QEMU x86-64 start to picker with Auto mode and no runtime provider | CPU-emulation cost |
| `provider_policy_denied` | QEMU start to picker/policy decision with provider present but no valid `SecureBoot=0` variable | An ARM64 boot attempt |

The current provider verifies an ARM64 PE/COFF file, stages its bytes in guest
RAM, checks a checksum, and executes a small **native x86-64** code page. It
does not execute ARM64 instructions. The policy-denied matrix is the available
provider-present case for the current firmware. Do not treat these startup
times as ARM64 translation overhead.

Each JSON record includes the exact case order, host and Python details,
OpenCore SHA-256/revision, QEMU version/path, firmware hashes, command result,
per-run metrics, and captured serial log paths. Failed measured attempts remain
in the output and make the command exit nonzero after writing the results.

## Equal-workload x86-64 versus ARM64 reference

Run the same freestanding EFI source compiled for each ISA:

```sh
python3 Arm64Runtime/Benchmarks/benchmark-cpu-isa.py \
  --harness-root ../arm64-extension --runs 5 --warmups 1
```

It emits serial markers around a 30-million-iteration integer recurrence, a
12-million-iteration data-dependent branch loop, 20 million scalar floating
point iterations, 96 MiB of total sequential memory traffic (48 MiB written
and 48 MiB read across 24 rounds), and 8 million dependent pointer loads over
a 4 MiB working set. The harness measures between
markers, excluding QEMU and UEFI startup from those workload phase timings.
QEMU startup is reported separately. Both guests use the same local QEMU build
and TCG, the same host, `clang -O2`, 256 MiB guest RAM, and one EFI CPU.
x86-64 is the same-ISA guest path; ARM64 is cross-ISA TCG.

`results/cpu-isa-smoke-20261230T201818Z.json` and its CSV contain 20 measured
runs per architecture after two warmups, with architecture order alternating.
The host was macOS 26.7.4 x86-64 with 8 logical CPUs; the local QEMU version
was 11.2.0. No other QEMU or test process was active at the start. The host
load and CPU frequency were not instrumented. Values below are milliseconds:
median / nearest-rank p95 / minimum / maximum / sample standard deviation.
The last column is the ratio of ARM64 to x86-64 medians.

| Metric | x86-64 TCG | ARM64 TCG | Median time ratio |
| --- | ---: | ---: | ---: |
| QEMU start to EFI workload start | 2291.58 / 2906.92 / 2063.37 / 2944.74 / 272.96 | 6367.12 / 6803.22 / 6157.34 / 6835.44 / 199.11 | 2.78× startup path |
| Integer recurrence, 30M iterations | 14.71 / 20.32 / 12.52 / 22.81 / 2.85 | 75.91 / 94.45 / 68.20 / 96.98 / 8.60 | 5.16× |
| Data-dependent branches, 12M iterations | 23.08 / 123.52 / 18.89 / 152.44 / 35.99 | 40.63 / 47.09 / 35.97 / 49.54 / 4.04 | 1.76× |
| Scalar floating point, 20M iterations | 684.11 / 862.23 / 587.24 / 878.63 / 95.46 | 560.87 / 740.79 / 469.79 / 769.08 / 84.22 | 0.82× |
| Sequential memory, 96 MiB total traffic | 46.84 / 59.28 / 37.87 / 73.25 / 8.19 | 44.87 / 52.95 / 32.72 / 60.41 / 7.40 | 0.96× |
| Dependent pointer loads, 8M | 647.09 / 874.17 / 294.43 / 904.93 / 173.07 | 646.40 / 1087.12 / 241.83 / 1089.44 / 273.35 | 1.00× |
| All five workload phases | 1396.38 / 1807.63 / 1019.59 / 1950.98 / 271.14 | 1391.67 / 1817.44 / 900.71 / 2041.09 / 334.14 | 1.00× |

The geometric mean of the five per-phase median time ratios is **1.48×**.
That weights each phase equally. Combined elapsed time weights each phase by
its duration and is **1.00×**. Rates derived from medians are 2.04B versus
0.395B integer iterations/s, 520M versus 295M branch iterations/s, 29.2M
versus 35.7M floating-point iterations/s, 2050 versus 2140 MiB/s, and 12.37M
versus 12.38M dependent loads/s. These are source-level operation rates, not
retired instructions or official benchmark scores.

The x86-64 branch phase has a large outlier (152.44 ms maximum, 123.52 ms
p95, versus 23.08 ms median); pointer-load and total-time variation is also
high. With 20 samples, nearest-rank p95 is the second-largest observation,
still too small for a stable tail-latency estimate. The cause of the outliers
is unknown. Treat the median ratios as this run's description, not a
repeatable performance guarantee. The raw per-run rows are retained in the
CSV/JSON.

The startup path uses different machine and firmware work (`q35` with OVMF for
x86-64, `virt` with AArch64 EDK2 for ARM64), so its 2.78× ratio is not CPU
translation overhead. Workload phases are a closer comparison, but still
include guest compiler output, firmware, QEMU TCG, and host scheduling effects.
The serial log is polled every 1 ms; phase intervals below 2 ms are not useful.

The earlier eight-run set is retained as
`results/cpu-isa-smoke-20261230T185710Z.json` and its CSV. In that run, nearest-
rank p95 selected the maximum. Do not mix its values with the 20-run set above.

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

## Interleaved 10-run picker matrix

`results/opencore-picker-smoke-20261230T200658Z.json` and its CSV contain 10
measured runs per case after two warmups. The cases were interleaved with
recorded seed `20261230`; all 24 invocations passed. The build was the XCODE5
DEBUG X64 EFI recorded by SHA-256 in the JSON file. The harness used local
QEMU 11.2.0 and the sibling OVMF/fixture tree. Times are milliseconds; each
cell gives median / nearest-rank p95 / minimum / maximum / sample SD / CV:

| Metric | Provider absent | Provider loaded, policy denied |
| --- | ---: | ---: |
| QEMU start to picker | 3243.21 / 3589.63 / 2883.70 / 3589.63 / 250.52 / 7.79% | 3059.26 / 3483.26 / 2946.81 / 3483.26 / 164.05 / 5.27% |
| Full harness script | 3855.39 / 4578.81 / 3485.37 / 4578.81 / 344.30 / 8.89% | 3644.07 / 4226.93 / 3522.15 / 4226.93 / 237.60 / 6.36% |

With 10 observations, nearest-rank p95 selects the maximum. These p95 values
are descriptive only and are not stable tail estimates. The full script time
includes test fixture preparation and QEMU teardown; startup-to-picker is the
closer firmware/picker metric. The provider-absent and policy-denied paths do
different work, so their medians cannot be interpreted as runtime-provider
cost or CPU translation slowdown. Small phase differences are also bounded by
the harness's 5 ms serial polling interval. The raw per-run metrics and serial
logs are in `results/opencore-picker-smoke-20261230T200658Z-logs/`.

The sibling test fixture's raw JSON also contains a `qemu_start_to_policy_ms`
field, but it is sampled only after the picker marker was already observed.
That field is excluded from the aggregate and table because it does not time
the policy decision accurately. The raw fixture JSON remains available under
the per-run log directory.

The provider-present case confirms the fail-closed policy behavior with this
OVMF: it does not expose a valid `SecureBoot=0` variable, so ARM64 dispatch is
withheld. A positive in-OpenCore ARM64 execution measurement remains
unavailable because the current provider does not execute ARM64 guest code.

## Current fork build validation

The OpenCore fork branch was built with the complete `build_oc.tool` wrapper
on 2026-12-30. The wrapper completed with exit code 0 after building X64 and
IA32 in DEBUG, RELEASE, and NOOPT with XCODE5, running 303 BaseTools tests,
packaging the release artifacts, compiling ACPI sample files, and checking
the configuration schema and sample plists. `ocvalidate` reported no issues
for `Docs/Sample.plist` and `Docs/SampleCustom.plist`. Separate host unit
checks passed for the ARM64 PE/COFF classifier (8 cases) and Secure Boot policy
helper (6 cases).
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

## Embench 1.0 native x86-64 reference

I ran the 19 Embench 1.0 workloads from pinned source commit
`0466a18e4f6b47e19598d7c6ba72916d54b68f65` on the local Intel Core i7 host
(macOS 25.6.0; system profiler reports 4.0 GHz and four cores with Hyper-
Threading). The run used Apple clang 21.0.0, `-O2 -fdata-sections
-ffunction-sections`, `-lm`, and the Apple linker `-Wl,-dead_strip`. Embench's
`run_native.py` measured each executable with `time -p`; there were three
observations per workload, in seeded shuffled order. The build used
`CPU_MHZ=4000` and one cache warmup.

The pinned native config has a GNU ld `-Wl,-gc-sections` flag, which Apple ld
rejects. For this host-only experiment I used a temporary copy of the config
with that flag replaced by `-Wl,-dead_strip`; the pinned checkout and
OpenCorePkg source were not modified. Because the linker option differs from
the reference build, and the sample is only three runs, this is a project
reference dataset rather than an official Embench score. The official
`time -p` parser has coarse timing resolution, so short tests are especially
noisy. Raw per-run observations and configuration are in
`results/embench-native-x86_64-20261230.json`.

| Embench workload | Median ms | Min–max ms |
| --- | ---: | ---: |
| aha-mont64 | 1310 | 1280–1390 |
| crc32 | 1450 | 1420–1470 |
| cubic | 50 | 50–60 |
| edn | 930 | 900–930 |
| huffbench | 780 | 700–890 |
| matmult-int | 420 | 410–430 |
| minver | 130 | 120–130 |
| nbody | 10 | 10–10 |
| nettle-aes | 790 | 770–990 |
| nettle-sha256 | 1140 | 1010–1160 |
| nsichneu | 690 | 660–730 |
| picojpeg | 940 | 930–970 |
| qrduino | 2530 | 2470–2550 |
| sglib-combined | 980 | 940–1060 |
| slre | 910 | 870–920 |
| st | 40 | 40–40 |
| statemate | 630 | 620–640 |
| ud | 1130 | 1050–1180 |
| wikisort | 90 | 90–110 |

This gives a reproducible native x86 workload set for later comparisons, but
not an ARM64 translation ratio. The same source needs a compatible ARM64 EFI
runner before we can compare it against TCG; the host currently lacks a Linux
TCG Embench guest and an in-OpenCore ARM64 execution backend.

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

## Interleaved 30-run OpenCore picker matrix

`results/opencore-picker-smoke-20261230T204429Z.json` and its CSV contain 30
measured runs per case after three warmups per case. The cases were
interleaved with seed `20261230`; all 60 measured invocations passed. One of
the three `provider_policy_denied` warmups failed its expected-marker check
(exit 1); the raw JSON and serial log are retained. The other five warmups
passed. This warmup failure does not alter the measured pass count, but it
should be investigated before treating the harness as fully stable. The
build, host, firmware and QEMU metadata are in the JSON file. Values are
milliseconds; each cell gives median / nearest-rank p95 / minimum / maximum /
sample SD / CV:

| Metric | Provider absent | Provider loaded, policy denied |
| --- | ---: | ---: |
| QEMU start to picker | 2807.28 / 3095.76 / 2663.33 / 3248.98 / 114.01 / 4.05% | 2827.68 / 3038.52 / 2682.97 / 3079.25 / 96.88 / 3.41% |
| Full harness script | 3358.57 / 3794.47 / 3182.91 / 3839.78 / 140.75 / 4.18% | 3368.09 / 3621.85 / 3182.38 / 3638.42 / 111.65 / 3.30% |

Nearest-rank p95 with 30 observations is descriptive and remains a weak
estimate of tail latency. The script time includes fixture setup and QEMU
teardown. Startup-to-picker is the more direct boot-path metric. The two cases
perform different checks, so their small median difference is not a provider
overhead measurement. Neither case executes ARM64 instructions: this is a
repeatability and picker smoke matrix only, not a slowdown result for the
proposed runtime. The raw per-run data and serial output are retained in
`results/opencore-picker-smoke-20261230T204429Z-logs/`.
