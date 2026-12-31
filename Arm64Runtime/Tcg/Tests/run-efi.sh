#!/bin/sh
set -eu

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
include_root=${EDK2_INCLUDE:-"$repo_root/../edk2-headers/MdePkg/Include"}
tools_root=${ARM64_EXTENSION_TOOLS:-"$repo_root/../arm64-extension/tools"}
firmware_root=${QEMU_FIRMWARE_DIR:-"$repo_root/../arm64-extension/build/qemu-edk2"}
qemu=${QEMU:-"$repo_root/../qemu-build/qemu-system-x86_64"}
zig=${ZIG:-"$tools_root/zig-x86_64-macos-0.15.2/zig"}
tmp_root=$(mktemp -d "${TMPDIR:-/tmp}/arm64-jit-pages-efi.XXXXXX")
console_log="$tmp_root/serial.log"
qemu_pid=
trap 'if [ -n "$qemu_pid" ]; then kill "$qemu_pid" 2>/dev/null || true; wait "$qemu_pid" 2>/dev/null || true; fi; rm -rf "$tmp_root"' EXIT HUP INT TERM

mkdir -p "$tmp_root/esp/EFI/BOOT"
set --
if [ -n "${OC_QEMU_TCG_LIBRARY:-}" ]; then
  set -- -DOC_ARM64_QEMU_TCG
fi
# Bound numeric values before passing them to the compiler.
probe_ram_mib=${OC_AMBROSIA_RAM_MIB:-64}
probe_steps=${OC_AMBROSIA_STEPS:-65536}
case "$probe_ram_mib:$probe_steps" in
  *[!0-9:]*|:*|*:) echo "Invalid Ambrosia resource limits" >&2; exit 1 ;;
esac
if [ "$probe_ram_mib" -lt 1 ] || [ "$probe_ram_mib" -gt 8192 ] ||
   [ "$probe_steps" -lt 1 ] || [ "$probe_steps" -gt 100000000 ]; then
  echo "Ambrosia resource limits out of range" >&2
  exit 1
fi
if [ -n "${OC_AMBROSIA_FIRMWARE:-}" ]; then
  python3 "$repo_root/Arm64Runtime/Tcg/Tests/PrepareAmbrosia.py" "$OC_AMBROSIA_FIRMWARE" "$tmp_root/AmbrosiaFixture.h"
  if [ -n "${OC_AMBROSIA_DISK:-}" ]; then set -- "$@" -DOC_AMBROSIA_BLOCK; fi
  set -- "$@" -DOC_AMBROSIA_SMOKE -I"$tmp_root" "-DOC_AMBROSIA_RAM_MIB=$probe_ram_mib" "-DOC_AMBROSIA_STEPS=$probe_steps"
fi
if [ -n "${OC_QEMU_RUNTIME_LIBRARY:-}" ]; then
  python3 "$repo_root/Arm64Runtime/Tcg/Tests/PrepareRunner.py" "$tmp_root/RunnerFixture.h"
  set -- "$@" -DOC_EFI_RUNNER_TEST -I"$tmp_root"
fi
if [ -n "${TCG_CAPTURE_LOG:-}" ]; then
  python3 "$repo_root/Arm64Runtime/Tcg/Tests/CaptureTcgBlock.py" "$TCG_CAPTURE_LOG" \
    > "$tmp_root/CapturedTcgBlock.h"
  set -- "$@" -DARM64_TCG_CAPTURE_TEST -I"$tmp_root"
fi
for source in \
  "$repo_root/Arm64Runtime/Loader/Arm64PeImage.c" \
  "$repo_root/Arm64Runtime/Loader/Arm64EfiRunner.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/RunnerTestEfi.c" \
  "$repo_root/Arm64Runtime/Tcg/X64JitCodePages.c" \
  "$repo_root/Arm64Runtime/Tcg/RuntimeConfig.c" \
  "$repo_root/Arm64Runtime/Tcg/RuntimeBackend.c" \
  "$repo_root/Arm64Runtime/Tcg/GuestMemory.c" \
  "$repo_root/Arm64Runtime/Tcg/GuestVirtualMemory.c" \
  "$repo_root/Arm64Runtime/Tcg/Mmu/Stage1.c" \
  "$repo_root/Arm64Runtime/Tcg/Exceptions/El1.c" \
  "$repo_root/Arm64Runtime/Tcg/System/Registers.c" \
  "$repo_root/Arm64Runtime/Platform/Timer/GenericTimer.c" \
  "$repo_root/Arm64Runtime/Platform/Mmio/Bus.c" \
  "$repo_root/Arm64Runtime/Platform/Mmio/Pl011.c" \
  "$repo_root/Arm64Runtime/Platform/Mmio/AvpRtc.c" \
  "$repo_root/Arm64Runtime/Platform/Mmio/Bdif.c" \
  "$repo_root/Arm64Runtime/Platform/Mmio/VmappleDoorbell.c" \
  "$repo_root/Arm64Runtime/Platform/Gic/GicV3.c" \
  "$repo_root/Arm64Runtime/Platform/Vmapple/Smccc.c" \
  "$repo_root/Arm64Runtime/Platform/Vmapple/ConfigPage.c" \
  "$repo_root/Arm64Runtime/Platform/Vmapple/EfiBlock.c" \
  "$repo_root/Arm64Runtime/Platform/Vmapple/TestEfiBlock.c" \
  "$repo_root/Arm64Runtime/Platform/Vmapple/Machine.c" \
  "$repo_root/Arm64Runtime/Platform/Vmapple/Run.c" \
  "$repo_root/Arm64Runtime/Efi/Console.c" \
  "$repo_root/Arm64Runtime/Efi/Memory.c" \
  "$repo_root/Arm64Runtime/Efi/BootServices.c" \
  "$repo_root/Arm64Runtime/Bridge/Arm64HostBridge.c" \
  "$repo_root/Arm64Runtime/Tcg/BlockIndex.c" \
  "$repo_root/Arm64Runtime/Tcg/Qemu/CpuInfo.c" \
  "$repo_root/Arm64Runtime/Tcg/Qemu/Decode/A64Decode.c" \
  "$repo_root/Arm64Runtime/Tcg/Qemu/Emitter/ScalarEmitter.c" \
  "$repo_root/Arm64Runtime/Tcg/Qemu/Port/Runtime/ProbeDecode.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/AbiCompileTest.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/BlockIndexTest.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/A64DecodeTest.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/ScalarEmitterTest.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/RuntimeExecutionTest.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/VirtualMemoryTest.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/AmbrosiaSmoke.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/JitCodePagesTestEfi.c" \
  "$repo_root/Arm64Runtime/Tcg/Tests/ProbeMemory.c"; do
  object="$tmp_root/$(basename "$source" .c).obj"
  clang --target=x86_64-pc-windows-msvc -std=c11 -O2 -ffreestanding -fshort-wchar \
    -fno-stack-protector -mno-red-zone -Wall -Wextra -Werror \
    -I"$include_root" -I"$include_root/X64" "$@" -c "$source" -o "$object"
done

set -- "$tmp_root/RuntimeBackend.obj" "$tmp_root/CpuInfo.obj"
if [ -n "${OC_QEMU_TCG_LIBRARY:-}" ]; then
  set -- "$tmp_root/RuntimeBackend.obj" "$OC_QEMU_TCG_LIBRARY"
fi
if [ -n "${OC_QEMU_RUNTIME_LIBRARY:-}" ]; then
  if [ -z "${OC_QEMU_TCG_LIBRARY:-}" ]; then
    echo "OC_QEMU_RUNTIME_LIBRARY requires OC_QEMU_TCG_LIBRARY" >&2
    exit 1
  fi
  set -- "$OC_QEMU_RUNTIME_LIBRARY" "$OC_QEMU_TCG_LIBRARY"
fi
"$zig" lld-link /subsystem:efi_application /entry:EfiMain /nodefaultlib \
  /machine:x64 /dynamicbase \
  /out:"$tmp_root/esp/EFI/BOOT/BOOTX64.EFI" \
  "$tmp_root/Arm64PeImage.obj" "$tmp_root/Arm64EfiRunner.obj" "$tmp_root/RunnerTestEfi.obj" \
  "$tmp_root/X64JitCodePages.obj" "$tmp_root/RuntimeConfig.obj" \
  "$tmp_root/GuestMemory.obj" "$tmp_root/GuestVirtualMemory.obj" "$tmp_root/Stage1.obj" "$tmp_root/El1.obj" "$tmp_root/Registers.obj" "$tmp_root/GenericTimer.obj" "$tmp_root/Bus.obj" "$tmp_root/Pl011.obj" "$tmp_root/AvpRtc.obj" "$tmp_root/Bdif.obj" "$tmp_root/VmappleDoorbell.obj" "$tmp_root/GicV3.obj" "$tmp_root/Smccc.obj" "$tmp_root/ConfigPage.obj" "$tmp_root/EfiBlock.obj" "$tmp_root/TestEfiBlock.obj" "$tmp_root/Machine.obj" "$tmp_root/Run.obj" "$tmp_root/Console.obj" "$tmp_root/Memory.obj" "$tmp_root/BootServices.obj" "$tmp_root/Arm64HostBridge.obj" "$tmp_root/BlockIndex.obj" \
  "$tmp_root/BlockIndexTest.obj" \
  "$tmp_root/A64Decode.obj" "$tmp_root/A64DecodeTest.obj" \
  "$tmp_root/ScalarEmitter.obj" "$tmp_root/ScalarEmitterTest.obj" "$tmp_root/ProbeDecode.obj" "$@" \
  "$tmp_root/AmbrosiaSmoke.obj" "$tmp_root/RuntimeExecutionTest.obj" "$tmp_root/VirtualMemoryTest.obj" \
  "$tmp_root/AbiCompileTest.obj" \
  "$tmp_root/JitCodePagesTestEfi.obj" "$tmp_root/ProbeMemory.obj"


cp "$firmware_root/edk2-i386-vars.fd" "$tmp_root/vars.fd"
python3 - "$tmp_root/vars.fd" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
data = path.read_bytes()
if len(data) < 512 * 1024:
    path.write_bytes(data + (b"\xff" * (512 * 1024 - len(data))))
PY

set --
if [ -n "${OC_AMBROSIA_DISK:-}" ]; then
  [ -f "$OC_AMBROSIA_DISK" ] || { echo "Disk image not found" >&2; exit 1; }
  set -- -device virtio-scsi-pci,id=smokescsi -drive "if=none,id=smokedisk,format=raw,readonly=on,file=$OC_AMBROSIA_DISK" -device scsi-hd,drive=smokedisk,bus=smokescsi.0
fi

"$qemu" -L "$firmware_root" -M q35 -accel tcg -m "${OC_EFI_VM_MEMORY:-256}" \
  -display none -monitor none -serial "file:$console_log" \
  -drive "if=pflash,format=raw,readonly=on,file=$firmware_root/edk2-x86_64-code.fd" \
  -drive "if=pflash,format=raw,file=$tmp_root/vars.fd" \
  -drive "format=raw,file=fat:rw:$tmp_root/esp" "$@" \
  >"$tmp_root/qemu.log" 2>&1 &
qemu_pid=$!

iteration=0
max_iterations=300
[ -z "${OC_AMBROSIA_FIRMWARE:-}" ] || max_iterations=1800
while [ "$iteration" -lt "$max_iterations" ]; do
  if [ -f "$console_log" ] && rg -q 'FAIL ' "$console_log"; then
    cat "$console_log" >&2
    exit 1
  fi
  if [ -f "$console_log" ] && rg -q 'PASS X64 JIT code-page lifecycle' "$console_log"; then
    if [ -n "${OC_AMBROSIA_FIRMWARE:-}" ] && ! rg -q 'PASS Ambrosia probe complete' "$console_log"; then
      sleep 0.1
      iteration=$((iteration + 1))
      continue
    fi
    cat "$console_log"
    if [ -n "${TCG_CAPTURE_LOG:-}" ] && ! rg -q 'PASS QEMU TCG captured AArch64 blocks and guest RAM in EFI' "$console_log"; then
      echo 'Missing captured TCG execution result' >&2
      exit 1
    fi
    exit 0
  fi
  if ! kill -0 "$qemu_pid" 2>/dev/null; then
    cat "$tmp_root/qemu.log" >&2
    [ ! -f "$console_log" ] || cat "$console_log" >&2
    exit 1
  fi
  sleep 0.1
  iteration=$((iteration + 1))
done

cat "$tmp_root/qemu.log" >&2
[ ! -f "$console_log" ] || cat "$console_log" >&2
exit 1
