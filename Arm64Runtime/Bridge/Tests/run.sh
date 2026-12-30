#!/bin/sh
set -eu

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
include_root=${EDK2_INCLUDE:-"$repo_root/../edk2-headers/MdePkg/Include"}
test_binary=$(mktemp "${TMPDIR:-/tmp}/arm64-host-bridge-test.XXXXXX")
trap 'rm -f "$test_binary"' EXIT HUP INT TERM

clang -std=c11 -fshort-wchar -Wall -Wextra -Werror \
  -I"$include_root" -I"$include_root/X64" \
  "$repo_root/Arm64Runtime/Bridge/Arm64HostBridge.c" \
  "$repo_root/Arm64Runtime/Bridge/Tests/Arm64HostBridgeTest.c" \
  -o "$test_binary"
"$test_binary"
