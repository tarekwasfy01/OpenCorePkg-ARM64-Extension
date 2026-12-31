# OpenCore build comparison

The recorded run built X64 DEBUG with CLANGPDB on the development Mac.
Both variants used the same initialized EDK II workspace and four build
jobs. The workspace already contained prior builds, so elapsed times
include incremental build effects. The standard build ran first.

The measurements cover build time and EFI file size only. They do not
measure picker latency, TCG throughput, or macOS performance. Reproduce
with `Arm64Runtime/Tools/build-opencore-variants.py` as described in
`Docs/OpenCore-Provider.md`. The script saves full logs and artifact hashes.
