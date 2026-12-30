# ARM64 guest-to-host device bridge

This module defines and validates the message envelope for a future
driver-specific bridge. The ARM64 guest issues `HVC #0x4F43` with X0 pointing
to the request and X1 to the response, both as offsets in guest RAM. The x86
host must copy the fixed request header, validate it with
`Arm64HostBridgeValidateRequest`, validate the response span with
`Arm64HostBridgeValidateGuestSpan`, and only then call the adapter registered
for that service.
Guest offsets are byte offsets from guest RAM; they are never host pointers.

The protocol has versioned operations for service discovery, open, close and
bounded service calls. Call payloads are service-specific and require a
separate documented contract. All payload access must go through a checked
guest-RAM copy routine. An adapter must never cast a guest-provided integer to
a host pointer or call an arbitrary guest-supplied function address.

The service identifiers reserve device classes for block, network, USB, audio,
input, entropy and display. They do not claim those services exist. The host
dispatcher is implemented and host-tested; production device adapters and the
TCG HVC exception hook are still absent. A service becomes available to a
guest only after an adapter is registered by a real provider.

This is a bridge ABI foundation, not a way to load an arbitrary x86-64 macOS
kext into ARM64 XNU. A per-device adapter can expose a narrow operation set to
an ARM64 guest driver. Supporting a particular legacy kext requires identifying
its kernel dependencies and either porting its guest-facing driver or proving
that its relevant host-side code has no x86 XNU dependency. See
[`../Docs/Hybrid-Kext-Execution.md`](../Docs/Hybrid-Kext-Execution.md).

`Arm64HostBridgeLib.inf` is registered as a separate library component in the
OpenCore DSC. The official build compiles it for X64 and IA32 in DEBUG, RELEASE
and NOOPT. No current OpenCore application links the library yet; the future
runtime provider is its intended consumer.

## Validation tests

With EDK II headers and clang available, run the host-side validator test:

```sh
Arm64Runtime/Bridge/Tests/run.sh
```

The 15 validator checks cover envelope shape, operation/service values, flags,
request IDs, maximum transfer size and guest-RAM bounds. Dispatcher checks
cover service registration, discovery, checked calls, missing adapters and
request/response overlap. They do not execute HVCs, provide production device
services, or load a kext.

`Tests/run-efi.sh` cross-builds a freestanding X64 EFI application, boots it
under the local OVMF/QEMU TCG fixture, and checks service registration, an
ESR-shaped HVC dispatch and the response. The test calls the decoder helper
with a constructed syndrome; it does not execute an ARM64 guest `HVC` or
exercise a TCG exception hook.
