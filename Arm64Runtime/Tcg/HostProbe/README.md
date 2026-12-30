# QEMU TCG host probe

Run `python3 Arm64Runtime/Tcg/HostProbe/run.py` from OpenCorePkg with the
existing sibling `qemu-build` and `arm64-extension` test tree. The script
relinks the locally built x86-64 QEMU 11.2.0 system objects in a temporary
directory. Its own entry point calls the original QEMU entry point directly
in that process. The guest fixture checks arithmetic flags, conditional
branches and a 64-bit store/load pair. The runner requires the guest pass
marker, the host entry marker and exit status zero.

The local run passed. This executable runs under macOS with the QEMU system
build's existing host libraries. The EFI milestone still requires replacing
those host dependencies and linking the translator into an EFI executable.
The probe compiles QEMU's original entry point from the existing checkout
with a renamed symbol. It refreshes two QMP objects against the generated
configuration because the local object cache mixed D-Bus configurations.

## Execute a captured block in X64 EFI

From the OpenCorePkg root, build the existing ARM probe and capture its
translation with the local QEMU build.

```sh
sh ../arm64-extension/tests/test-tcg.sh
trace_dir=$(mktemp -d)
../qemu-build/qemu-system-aarch64 -M virt -accel tcg,thread=single \
  -cpu max,sve=off,sme=off -m 256 -display none -serial stdio \
  -monitor none -nic none -semihosting-config enable=on,target=native \
  -kernel ../arm64-extension/build/cpu-probe.elf \
  -d in_asm,out_asm -D "$trace_dir/tcg.log"
TCG_CAPTURE_LOG="$trace_dir/tcg.log" Arm64Runtime/Tcg/Tests/run-efi.sh
```

The optional EFI test accepts only the audited prologue and two blocks
from this build. It preserves their relative addresses when copying them into
EFI code pages. The firmware calls the prologue with the SysV calling
convention and checks X2, carry, and the next guest PC. The scalar fixture
replaces the epilogue's three-byte AVX instruction with NOPs because the test
firmware leaves OSXSAVE disabled. The second block checks a 64-bit store and
load through a synthetic QEMU TLB entry, plus separate read and write misses.
The test redirects the captured slow paths to return zero because the original
macOS helper addresses are invalid in EFI. Other QEMU builds may emit different code
and will be rejected by the fixture's digest checks.

This covers pretranslated arithmetic, branch and RAM access blocks under OVMF.
QEMU still generates the blocks on macOS. Dynamic translation in firmware,
real TLB refill, guest exceptions and the runtime provider remain open.
