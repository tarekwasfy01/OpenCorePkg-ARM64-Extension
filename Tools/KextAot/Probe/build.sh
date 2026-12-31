#!/usr/bin/env bash
set -euo pipefail
src="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
out="${1:?Pass a build directory}"
: "${ZIG:?Set ZIG to the Zig executable for ld.lld}"
mkdir -p "$out/zig-cache"
export ZIG_GLOBAL_CACHE_DIR="$out/zig-cache"
flags=(--target=aarch64-none-elf -ffreestanding -fno-stack-protector
    -fno-builtin -mgeneral-regs-only -mstrict-align -fno-unwind-tables -O2)
clang --target=aarch64-none-elf -c "$src/boot.s" -o "$out/boot.o"
clang "${flags[@]}" -c "$src/console.c" -o "$out/console.o"
clang "${flags[@]}" -I "$src/fadec" -c "$src/translate.c" -o "$out/translate.o"
clang "${flags[@]}" -I "$src/fadec" -c "$src/fadec/decode.c" -o "$out/decode.o"
clang -target arm64e-apple-macos26.0 -mkernel -nostdlib \
    -Wl,-kext,-undefined,dynamic_lookup "$src/link-template.s" -o "$out/kext-template"
python3 "$src/verify_template.py" "$out/kext-template"
(
    cd "$out"
    cat > template.s <<'ASM'
.section .rodata.template,"a"
.global aot_kext_template, aot_kext_template_end
aot_kext_template:
.incbin "kext-template"
aot_kext_template_end:
ASM
    clang --target=aarch64-none-elf -c template.s -o template.o
)
"$ZIG" ld.lld --fatal-warnings -T "$src/flash.ld" -o "$out/firmware.elf" \
    "$out/boot.o" "$out/console.o" "$out/translate.o" "$out/decode.o" "$out/template.o"
python3 "$src/elf_to_rom.py" "$out/firmware.elf" "$out/firmware.rom"
