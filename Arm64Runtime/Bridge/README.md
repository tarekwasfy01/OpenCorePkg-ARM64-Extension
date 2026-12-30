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
input, entropy and display. They do not claim those services exist. Each
service becomes available only when an implementation and tests are added.

This is a bridge ABI foundation, not a way to load an arbitrary x86-64 macOS
kext into ARM64 XNU. A per-device adapter can expose a narrow operation set to
an ARM64 guest driver. Supporting a particular legacy kext requires identifying
its kernel dependencies and either porting its guest-facing driver or proving
that its relevant host-side code has no x86 XNU dependency. See
[`../Docs/Hybrid-Kext-Execution.md`](../Docs/Hybrid-Kext-Execution.md).

## Validation tests

With EDK II headers and clang available, run the host-side validator test:

```sh
Arm64Runtime/Bridge/Tests/run.sh
```

The 15 checks cover envelope shape, operation/service values, flags, request
IDs, maximum transfer size and guest-RAM bounds. They do not execute HVCs,
dispatch a device service, or load a kext.
