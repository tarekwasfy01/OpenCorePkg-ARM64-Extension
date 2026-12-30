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
