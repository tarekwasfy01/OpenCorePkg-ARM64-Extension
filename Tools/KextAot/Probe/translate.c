#include "fadec/fadec.h"

enum { INPUT_ADDRESS = 0x41000000, MAX_OBJECT = 65536, HEADER_SIZE = 32 };
enum { MH_MAGIC_64 = 0xfeedfacf, CPU_X86_64 = 0x01000007,
       CPU_ARM64 = 0x0100000c, MH_OBJECT = 1, MH_KEXT_BUNDLE = 11, LC_SEGMENT_64 = 0x19,
       LC_SYMTAB = 2, LC_DYSYMTAB = 11 };
extern void boot_aot_output(const uint8_t *, size_t);
static uint32_t generated[8] __attribute__((aligned(64)));
static uint32_t output[76];

static uint32_t read32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int name_is(const uint8_t *p, const char *name) {
    for (; *name; ++name, ++p)
        if (*p != (uint8_t)*name)
            return 0;
    return *p == 0;
}

struct object_info {
    uint32_t length, reloc_offset, reloc_count;
    uint32_t text_address, linked;
    const uint8_t *symtab, *dysymtab;
};

static int bounded(uint32_t offset, uint32_t count, uint32_t size) {
    return offset <= size && count <= size - offset;
}

static const uint8_t *find_text(const uint8_t *file, uint32_t size, struct object_info *info) {
    if (size < HEADER_SIZE || size > MAX_OBJECT || read32(file) != MH_MAGIC_64 ||
        read32(file + 4) != CPU_X86_64)
        return 0;
    uint32_t type = read32(file + 12);
    if (type != MH_OBJECT && type != MH_KEXT_BUNDLE)
        return 0;
    info->linked = type == MH_KEXT_BUNDLE;
    int seen_linkedit = 0;
    uint32_t limit = read32(file + 20);
    if (limit > size - HEADER_SIZE)
        return 0;
    limit += HEADER_SIZE;
    uint32_t cursor = HEADER_SIZE;
    const uint8_t *text = 0;
    for (uint32_t i = 0; i < read32(file + 16); ++i) {
        if (limit - cursor < 8)
            return 0;
        const uint8_t *cmd = file + cursor;
        uint32_t bytes = read32(cmd + 4);
        if (bytes < 8 || bytes > limit - cursor)
            return 0;
        if (read32(cmd) == LC_SEGMENT_64) {
            if (bytes == 72 && info->linked && text && !seen_linkedit &&
                read32(cmd + 64) == 0 && name_is(cmd + 8, "__LINKEDIT")) {
                seen_linkedit = 1;
                cursor += bytes;
                continue;
            }
            if (text || bytes != 152 || read32(cmd + 64) != 1 ||
                (info->linked && (!name_is(cmd + 8, "__TEXT") ||
                                  read32(cmd + 24) || read32(cmd + 28))))
                return 0;
            const uint8_t *section = cmd + 72;
            uint32_t n = read32(section + 40);
            uint32_t offset = read32(section + 48);
            if (!name_is(section, "__text") || !name_is(section + 16, "__TEXT") ||
                read32(section + 44) || offset < limit ||
                offset > size || n > size - offset)
                return 0;
            text = file + offset;
            info->length = n;
            if (read32(section + 36))
                return 0;
            info->text_address = read32(section + 32);
            if (info->linked && info->text_address != offset)
                return 0;
            info->reloc_offset = read32(section + 56);
            info->reloc_count = read32(section + 60);
        } else if (read32(cmd) == LC_SYMTAB) {
            if (info->symtab || bytes != 24)
                return 0;
            info->symtab = cmd;
        } else if (read32(cmd) == LC_DYSYMTAB) {
            if (info->dysymtab || bytes != 80)
                return 0;
            info->dysymtab = cmd;
        } else if (info->linked && !((read32(cmd) == 0x1b && bytes == 24) ||
                                     (read32(cmd) == 0x2a && bytes == 16))) {
            return 0;
        }
        cursor += bytes;
    }
    if (info->linked) {
        if (!seen_linkedit || !info->dysymtab || info->reloc_count ||
            read32(info->dysymtab + 76))
            return 0;
        info->reloc_offset = read32(info->dysymtab + 64);
        info->reloc_count = read32(info->dysymtab + 68);
        if (info->reloc_count != 1)
            return 0;
    }
    return cursor == limit ? text : 0;
}

static int decode(const uint8_t *text, uint32_t n, uint32_t *mask) {
    FdInstr instruction;
    if (n != 8 || fd_decode(text, n, 64, 0, &instruction) != 2 ||
        FD_TYPE(&instruction) != FDI_MOV || text[0] != 0x89 || text[1] != 0xf8)
        return 0;
    if (fd_decode(text + 2, n - 2, 64, 0, &instruction) != 5 ||
        FD_TYPE(&instruction) != FDI_AND || text[2] != 0x25)
        return 0;
    *mask = (uint32_t)FD_OP_IMM(&instruction, 1);
    return text[7] == 0xc3 && fd_decode(text + 7, 1, 64, 0, &instruction) == 1 &&
           FD_TYPE(&instruction) == FDI_RET;
}

static int decode_zero(const uint8_t *text, uint32_t n) {
    FdInstr instruction;
    return n == 3 && text[0] == 0x31 && text[1] == 0xc0 && text[2] == 0xc3 &&
           fd_decode(text, 2, 64, 0, &instruction) == 2 &&
           FD_TYPE(&instruction) == FDI_XOR &&
           fd_decode(text + 2, 1, 64, 0, &instruction) == 1 &&
           FD_TYPE(&instruction) == FDI_RET;
}

static int decode_constant(const uint8_t *text, uint32_t n, uint32_t *value) {
    FdInstr instruction;
    return n == 6 && text[0] == 0xb8 && fd_decode(text, 5, 64, 0, &instruction) == 5 &&
           (FD_TYPE(&instruction) == FDI_MOV || FD_TYPE(&instruction) == FDI_MOVABS) &&
           text[5] == 0xc3 &&
           fd_decode(text + 5, 1, 64, 0, &instruction) == 1 &&
           FD_TYPE(&instruction) == FDI_RET &&
           ((*value = read32(text + 1)), 1);
}

static void emit_object(void) {
    output[0] = MH_MAGIC_64;
    output[1] = CPU_ARM64;
    output[2] = 2;  /* CPU_SUBTYPE_ARM64E */
    output[3] = MH_OBJECT;
    output[4] = 1;
    output[5] = 152;
    output[8] = LC_SEGMENT_64;
    output[9] = 152;
    output[16] = 16;
    output[18] = 184;
    output[20] = 16;
    output[22] = 7;
    output[23] = 5;
    output[24] = 1;
    output[26] = 0x65745f5f; /* __text */
    output[27] = 0x00007478;
    output[30] = 0x45545f5f; /* __TEXT */
    output[31] = 0x00005458;
    output[36] = 16;
    output[38] = 184;
    output[39] = 2;
    output[42] = 0x80000400;
    for (unsigned i = 0; i < 4; ++i)
        output[46 + i] = generated[i];
    boot_aot_output((const uint8_t *)output, 200);
}


/* Only a zero-addend external x86 BRANCH on the immediate of jmp _memcmp. */
static int memcmp_relocation(const uint8_t *file, uint32_t size, const struct object_info *info) {
    if (info->reloc_count != 1 || !info->symtab ||
        !bounded(info->reloc_offset, 8, size))
        return 0;
    const uint8_t *reloc = file + info->reloc_offset;
    uint32_t bits = read32(reloc + 4);
    uint32_t index = bits & 0x00ffffff;
    uint32_t symbols = read32(info->symtab + 8);
    uint32_t count = read32(info->symtab + 12);
    uint32_t strings = read32(info->symtab + 16);
    uint32_t string_size = read32(info->symtab + 20);
    if (read32(reloc) != (info->linked ? info->text_address : 0) + 7 || bits >> 24 != 0x2d || index >= count ||
        count > size / 16 || !bounded(symbols, count * 16, size) ||
        !bounded(strings, string_size, size))
        return 0;
    const uint8_t *symbol = file + symbols + index * 16;
    uint32_t name = read32(symbol);
    if (info->linked) {
        const uint8_t *defined = file + symbols;
        uint32_t defined_name = read32(defined);
        if (count != 2 || index != 1 || read32(defined + 4) != 0x10f ||
            read32(defined + 8) != info->text_address || read32(defined + 12) ||
            !bounded(defined_name, sizeof("_probe"), string_size) ||
            !name_is(file + strings + defined_name, "_probe"))
            return 0;
    }
    uint32_t expected_type = info->linked ? 0xfe000001 : 1;
    return read32(symbol + 4) == expected_type && read32(symbol + 8) == 0 &&
           read32(symbol + 12) == 0 && bounded(name, sizeof("_memcmp"), string_size) &&
           name_is(file + strings + name, "_memcmp");
}

static void sync_code(void) {
    __asm__ volatile ("dc cvau, %0; dsb ish; ic ivau, %0; dsb ish; isb"
                      : : "r"(generated) : "memory");
}

static int mock_memcmp(const void *lhs, const void *rhs, size_t count) {
    const uint8_t *a = lhs, *b = rhs;
    for (size_t i = 0; i < count; ++i)
        if (a[i] != b[i])
            return (int)a[i] - (int)b[i];
    return 0;
}

static void emit_import_object(void) {
    /* Same segment and section layout as emit_object, with a second load command. */
    output[0] = MH_MAGIC_64;
    output[1] = CPU_ARM64;
    output[2] = 0xc0000002; /* arm64e kernel ABI, version 0 */
    output[3] = MH_OBJECT;
    output[4] = 3;
    output[5] = 200;
    output[8] = LC_SEGMENT_64;
    output[9] = 152;
    output[16] = 16;
    output[18] = 232;
    output[20] = 16;
    output[22] = 7;
    output[23] = 5;
    output[24] = 1;
    output[26] = 0x65745f5f;
    output[27] = 0x00007478;
    output[30] = 0x45545f5f;
    output[31] = 0x00005458;
    output[36] = 16;
    output[38] = 232;
    output[39] = 2;
    output[40] = 248;
    output[41] = 1;
    output[42] = 0x80000400;
    output[46] = LC_SYMTAB;
    output[47] = 24;
    output[48] = 256;
    output[49] = 2;
    output[50] = 288;
    output[51] = 16;
    output[52] = 0x32;  /* LC_BUILD_VERSION */
    output[53] = 24;
    output[54] = 1;     /* PLATFORM_MACOS */
    output[55] = 26 << 16;
    output[58] = generated[0];
    output[59] = generated[1];
    output[60] = generated[2];
    output[61] = 0x14000000;  /* B with zero addend */
    output[62] = 12;
    output[63] = 0x2d000001;  /* ARM64_RELOC_BRANCH26, symbol 1 */
    output[64] = 1;
    output[65] = 0x0000010f;  /* N_EXT | N_SECT, section 1 */
    output[68] = 8;
    output[69] = 1;           /* N_EXT | N_UNDF */
    static const char names[16] = "\0_probe\0_memcmp";
    for (unsigned i = 0; i < sizeof(names); ++i)
        ((uint8_t *)output)[288 + i] = (uint8_t)names[i];
    boot_aot_output((const uint8_t *)output, sizeof(output));
}

extern const uint8_t aot_kext_template[], aot_kext_template_end[];
static uint8_t linked_output[65536];

static void emit_linked_probe(void) {
    size_t size = (uintptr_t)aot_kext_template_end - (uintptr_t)aot_kext_template;
    for (size_t i = 0; i < size; ++i)
        linked_output[i] = aot_kext_template[i];
    /* The linker provides the authenticated import stub and the final B target.
       Only the three instructions for the translated body are overwritten. */
    for (unsigned i = 0; i < 12; ++i)
        linked_output[0x4000 + i] = (uint8_t)(generated[i / 4] >> (8 * (i % 4)));
    boot_aot_output(linked_output, size);
}

static int translate_memcmp(const uint8_t *file, uint32_t size, const uint8_t *text,
                            const struct object_info *info) {
    FdInstr instruction;
    if (info->length != 11 || text[0] != 0x81 || text[1] != 0xe2 ||
        text[6] != 0xe9 || read32(text + 7) != 0 ||
        !memcmp_relocation(file, size, info) ||
        fd_decode(text, 6, 64, 0, &instruction) != 6 || FD_TYPE(&instruction) != FDI_AND)
        return 2;
    uint32_t mask = (uint32_t)FD_OP_IMM(&instruction, 1);
    if (fd_decode(text + 6, 5, 64, 0, &instruction) != 5 || FD_TYPE(&instruction) != FDI_JMP)
        return 2;

    generated[0] = 0x52800009 | ((mask & 0xffff) << 5);
    generated[1] = 0x72a00009 | ((mask >> 16) << 5);
    generated[2] = 0x0a090042;  /* and w2, w2, w9 */
    generated[3] = 0x58000070;  /* ldr x16, literal at +12 */
    generated[4] = 0xd61f0200;  /* br x16 */
    uintptr_t binding = (uintptr_t)mock_memcmp;
    generated[6] = (uint32_t)binding;
    generated[7] = (uint32_t)((uint64_t)binding >> 32);
    sync_code();

    int (*volatile translated)(const void *, const void *, size_t) = (void *)generated;
    static const uint8_t a[16] = {2, 4, 6};
    static const uint8_t b[16] = {2, 4, 8};
    for (size_t i = 0; i < 6; ++i) {
        size_t length = i & mask;
        if (length > sizeof(a) || translated(a, b, i) != mock_memcmp(a, b, length))
            return 1;
    }
    if (info->linked)
        emit_linked_probe();
    else
        emit_import_object();
    return 0;
}

int aot_smoke_cases(void) {
    const uint8_t *input = (const uint8_t *)(uintptr_t)INPUT_ADDRESS;
    uint32_t size = read32(input), mask = 0;
    struct object_info info;
    info.length = info.reloc_offset = info.reloc_count = 0;
    info.symtab = info.dysymtab = 0;
    const uint8_t *text = find_text(input + 4, size, &info);
    if (!text)
        return 2;
    if (info.reloc_count)
        return translate_memcmp(input + 4, size, text, &info);
    if (!decode(text, info.length, &mask)) {
        if (decode_zero(text, info.length)) {
            generated[0] = 0x2a1f03e0;  /* mov w0, wzr */
            generated[1] = 0xd65f03c0;  /* ret */
            generated[2] = 0xd503201f;  /* nop */
            generated[3] = 0xd503201f;  /* nop */
            __asm__ volatile ("dc cvau, %0; dsb ish; ic ivau, %0; dsb ish; isb"
                              : : "r"(generated) : "memory");
            uint32_t (*volatile translated_zero)(uint32_t) = (void *)generated;
            const uint32_t zero_cases[] = {0, 1, 0xffffffff, 0x87654321};
            for (unsigned i = 0; i < sizeof(zero_cases) / sizeof(*zero_cases); ++i)
                if (translated_zero(zero_cases[i]) != 0)
                    return 1;
            emit_object();
            return 0;
        }
        uint32_t constant = 0;
        if (!decode_constant(text, info.length, &constant))
            return 2;
        generated[0] = 0x52800000 | ((constant & 0xffff) << 5);
        generated[1] = 0x72a00000 | ((constant >> 16) << 5);
        generated[2] = 0xd65f03c0;
        generated[3] = 0xd503201f;
        __asm__ volatile ("dc cvau, %0; dsb ish; ic ivau, %0; dsb ish; isb"
                          : : "r"(generated) : "memory");
        uint32_t (*volatile translated_constant)(uint32_t) = (void *)generated;
        const uint32_t constant_cases[] = {0, 1, 0xffffffff, 0x87654321};
        for (unsigned i = 0; i < sizeof(constant_cases) / sizeof(*constant_cases); ++i)
            if (translated_constant(constant_cases[i]) != constant)
                return 1;
        emit_object();
        return 0;
    }

    generated[0] = 0x52800009 | ((mask & 0xffff) << 5);  /* movz w9, #lo */
    generated[1] = 0x72a00009 | ((mask >> 16) << 5);     /* movk w9, #hi, lsl #16 */
    generated[2] = 0x0a090000;                          /* and w0, w0, w9 */
    generated[3] = 0xd65f03c0;                          /* ret */
    __asm__ volatile ("dc cvau, %0; dsb ish; ic ivau, %0; dsb ish; isb"
                      : : "r"(generated) : "memory");
    uint32_t (*volatile translated)(uint32_t) = (void *)generated;
    const uint32_t cases[] = {0, 1, 3, 0xffffffff, 0x87654321, 0x80000000};
    for (unsigned i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        if (translated(cases[i]) != (cases[i] & mask))
            return 1;
    emit_object();
    return 0;
}
