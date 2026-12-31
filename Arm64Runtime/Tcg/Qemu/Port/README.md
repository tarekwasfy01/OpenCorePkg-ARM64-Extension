# QEMU TCG EFI probe

This experimental module compiles the original QEMU 11.2.0 TCG IR, optimizer,
register allocator and x86-64 backend. It can also be linked into the
bounded `Arm64TcgRuntime` implementation through the EDK II libraries.
The application executes generated x86-64 code in OVMF with W^X page
permissions. It also feeds the existing QEMU-derived A64 decoder into a
small test translator.

## Reproduce

Run from the OpenCorePkg root. The runner defaults to the sibling build
directories used in this workspace.

```sh
python3 Arm64Runtime/Tcg/Qemu/Port/RunEfiProbe.py \
  --report /tmp/oc-tcg-serial.log --metrics /tmp/oc-tcg-metrics.json
```

For another installation, pass `--edk2`, `--zig`, `--qemu` and
`--firmware`. The EDK II include directory must contain `X64`. The
firmware directory must contain `edk2-x86_64-code.fd` and
`edk2-i386-vars.fd`. Clang and Python 3 are required. The build alone can be
run with `BuildProbe.py --output /tmp/oc-tcg-objects`.

The GNU Windows target retains the Microsoft x64 calling convention while
using unsigned enum bitfields as expected by this QEMU code. Clang's MSVC
target treats those bitfields differently. Both targets produce COFF, and
the EDK II fixture is built with the MSVC target. The port explicitly
disables thread-local storage for this single-vCPU test.

## What passed

The EFI application checks rejection of an unsupported instruction, then
compiles and runs arithmetic and branch fixtures. It compares 40
eight-instruction cases against standalone QEMU A64 register and NZCV
results. It checks all 256 condition/flag combinations, indirect branches,
link registers, bounded loads and stores, signed extensions and precise
fault state. A generated ARM64 PE32+ EFI fixture is loaded into a guest
image buffer and its entry instructions execute through the TCG probe.
Generated x64 code is executed after pages change from writable to
read-only and executable.

The PE loader also has independent bounds and relocation tests:

```sh
python3 Arm64Runtime/Loader/Tests/TestPeImage.py
```

The loader handles a limited EFI application subset and DIR64 relocations.
It rejects imports, TLS and CLR. It does not authenticate images or
implement EFI services. The fixture uses a test ABI, so this does not
demonstrate booting Apple's firmware or macOS.

The recorded sample is in `Results/ovmf-probe.json`. The benchmark runs
10,000 calls per trial, with five trials and min/median/max virtual TSC
ticks. Its x64 C baseline implements the same six-instruction fixture
with volatile state accesses. The reported ratio includes function-call
and TCG prologue overhead. It is measured inside OVMF running under
QEMU x86 TCG, so the virtual TSC and host scheduling affect the result.
It is not a native hardware measurement or a macOS performance estimate.

## Boundaries

The translator is intentionally small. Supported instructions and
operand restrictions are in `Runtime/ProbeDecode.c`. Memory operations use
a single bounded flat RAM window, without an ARM MMU or device mapping.
Branches terminate a block. The test host uses a bounded, coalescing arena,
single-thread hash tables and fail-stop hooks for unsupported helpers, MMU
operations, logging and overflow recovery. It is unsuitable for a production
runtime.

The test does not execute QEMU's full AArch64 translator, implement
system-mode CPU state or provide boot services after ExitBootServices.

## EDK II runtime integration

`QemuTcgLib.inf` builds the QEMU backend with CLANGPDB for X64.
`Arm64QemuRuntimeLib.inf` uses it for the public runtime API. The runtime
caches the most recent block by its instruction bytes. Cache misses switch
code pages between writable and executable. The runtime exposes translation,
hit and miss counters through `Arm64TcgRuntimeGetStats`. It supports one owner at a time. Stage-1 mappings
are resolved before each memory instruction. SVC/ERET and intercepted HVC
are handled by the restricted EL1 model.

For an EDK II workspace with OpenCorePkg and MdePkg:

```sh
build -a X64 -b DEBUG -t CLANGPDB -p OpenCorePkg/Arm64Runtime/Tcg/Qemu/Port/QemuTcgTest.dsc
```

The OpenCore platform also accepts `-D ARM64_QEMU_TCG_ENABLE=TRUE` to
select these libraries. The default remains the scalar backend for existing
toolchains. CLANGPDB is currently the tested toolchain. The QEMU build flags
are not yet ported to XCODE5.

To test the EDK-built archives, set the two paths to the corresponding
`.lib` files in the build output:

```sh
OC_QEMU_TCG_LIBRARY=/path/to/Arm64QemuTcgLib.lib \
OC_QEMU_RUNTIME_LIBRARY=/path/to/Arm64QemuRuntimeLib.lib \
  sh Arm64Runtime/Tcg/Tests/run-efi.sh
```

The serial output must include `PASS QEMU TCG runtime backend`. This test
exercises the runtime API in an EFI application. The picker still has no
complete boot provider, and there is no verified macOS boot. Missing pieces
include the full ARM system translator, architectural exceptions and
interrupts, system registers, device models, Apple firmware handoff and
runtime ownership after ExitBootServices. The bounded allocator and trap
hooks are not suitable for an unrestricted guest.

## Sources and licenses

`UPSTREAM.sha256` records the SHA-256 of each imported QEMU file relative
to `Upstream`. The build verifies those hashes. Original copyright and
license notices remain in the imported files. QEMU's COPYING and
COPYING.LIB are in the parent directory. Port code is GPL-2.0-or-later.

The [steelbrain experiment](https://github.com/steelbrain/experiment-macOS-arm64-on-linux-x86)
reports macOS 27 desktop boots using a pinned reims-vgpu QEMU and Ambrosia.
Its README documents the 24 MHz timer, HVC behavior, DMA doorbell and
SME feature selection relevant to vmapple under TCG. Its Linux Vulkan and
shared-memory stack is host-specific. These are research references for a
future EFI machine port. No claim is made that the reported Linux boot works
in this EFI probe. Review the licenses of individual upstream repositories
before importing their code.
