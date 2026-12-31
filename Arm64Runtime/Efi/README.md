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
