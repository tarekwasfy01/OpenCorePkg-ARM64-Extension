# Guest EFI console prototype

The adapter creates a 64-bit EFI system table and a simple text-output
protocol in caller-reserved guest RAM. The system table has a CRC32 and its
ConOut pointer leads to an OutputString HVC trampoline. Guest addresses are
flat RAM offsets. The host must recognize HVC #0x4F44 and dispatch only for
the configured trampoline, then place the returned EFI_STATUS in X0. The
EFI regression test follows the table pointers, calls through BLR, dispatches
the HVC and returns to the guest caller.

Only OutputString is implemented. Boot and runtime services, memory maps,
image handles, other console methods, virtual-address resolution and the
ExitBootServices lifecycle are absent. The sink consumes UTF-16 synchronously
while the single guest CPU is stopped. The caller must enforce guest memory
permissions and prevent concurrent modification during dispatch. This is
a test adapter and is not an Apple boot firmware.

Run the host checks from the repository root.

```sh
cc -std=c11 -Wall -Wextra -Werror Arm64Runtime/Efi/{Console.c,TestConsole.c} -o /tmp/oc-console-test
/tmp/oc-console-test
```

Run `Arm64Runtime/Tcg/Tests/run-efi.sh` for the OVMF guest execution test.

## Boot memory services

`Memory.c` manages a caller-reserved, page-aligned guest arena with a sorted
allocation list. It supports AllocateAnyPages, AllocateMaxAddress,
AllocateAddress, partial page frees, and page-backed pools. The memory map
reports EFI descriptors for that arena and changes its key on allocation
changes. ExitBootServices checks the current key and freezes the guest
allocator. It never exits the host firmware's boot services.

`BootServices.c` creates the 64-bit EFI boot-services table and links it into
the system table. The supported entries have separate HVC trampolines.
Other entries return EFI_UNSUPPORTED through a common trampoline. The caller
must reserve the tables and stubs outside the allocation arena, supply the
image handle, and dispatch HVC exits. Only the six memory/lifecycle entries
are implemented. The table contains no working protocol, event, image, or
runtime services. Guest RAM is flat and the caller must enforce mappings and
permissions. The map describes only the arena, so this is not yet a complete
firmware memory map.

Host tests can be run with

```sh
cc -std=c11 -Wall -Wextra -Werror Arm64Runtime/Efi/{Console.c,Memory.c,BootServices.c,TestBootServices.c} -o /tmp/oc-boot-test
/tmp/oc-boot-test
```

The EFI regression checks the table offsets against EDK II headers and
executes a guest GetMemoryMap call through the table and HVC trampoline.
