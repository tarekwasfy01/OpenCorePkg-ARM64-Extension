# ARM64e Kext AOT preflight

The OpenCore build enables `MACHO_LIB_ACCEPT_ARM64` for the Mach-O library.
The 64-bit parser accepts a direct ARM64 Mach-O slice and uses the ARM64 fat
slice selector when the input is universal. The existing x86 path remains the
default for Intel kernels.

`OcLoadKernelSupport` runs an AOT preflight for enabled `Kernel -> Add`
entries whose comment contains `AOT`. The preflight uses the normal
`OcKernelLoadAndReserveKext` path with `CacheTypePrelinked`. This reads the
bundle's `Info.plist`, reads its executable, calls the common Mach-O parser,
and reports an accepted or rejected result. The copied entry is temporary and
all preflight buffers are released.

This hook is deliberately limited to entries marked by the `AOT` comment so
normal configurations do not read every Kext twice. A successful preflight is
an input and parser check. It does not claim that XNU will start the driver.
The normal kernel hook still performs the actual cache injection after an
Apple kernel has been opened.

The QEMU test uses a linked x86_64 KEXTBUNDLE as input. The ARM64 bare-metal
translator creates an arm64e KEXTBUNDLE before OpenCore starts. OpenCore then
reports the `Kernel/Add` preflight as accepted. `ocvalidate` checks the
resulting configuration.
