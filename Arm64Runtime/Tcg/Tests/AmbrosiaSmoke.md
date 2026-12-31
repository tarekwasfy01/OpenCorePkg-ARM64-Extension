# Ambrosia EFI probe

The optional probe executes the public Ambrosia firmware in the EFI runtime.
The firmware must be supplied with `OC_AMBROSIA_FIRMWARE`. The QEMU TCG
libraries must be provided as described by the test script.

Set `OC_AMBROSIA_DISK` to a local raw disk image to expose it as the root
BDIF disk. The script attaches the image as a read-only QEMU SCSI disk. The probe selects
the largest whole disk with a SCSI device path. QEMU opens the image read only.
Set `OC_EFI_VM_MEMORY=512` for the disk probe. With a disk attached the
probe allocates 64 MiB of guest RAM by default. Set `OC_AMBROSIA_RAM_MIB`
to change this allocation and `OC_EFI_VM_MEMORY` to fit the guest allocation
and EFI overhead. Set `OC_AMBROSIA_STEPS` to change the instruction limit. The image is opened read only.

The probe captures the first 1023 serial bytes and stops at a wait instruction,
an unsupported operation, or the instruction limit. Its PASS marker means
the diagnostic finished. It does not certify a successful boot. The guest
clock advances one microsecond per executed guest instruction and is unsuitable for performance
comparisons. The TSC metric includes the EFI harness overhead.

An empty raw image was verified to reach the GPT parser and report a missing
header. A macOS installation requires a compatible Apple Silicon disk,
additional platform devices and a substantially larger memory and execution
budget. The probe does not yet boot macOS.
