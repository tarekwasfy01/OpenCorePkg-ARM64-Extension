/* Minimal TB layout for the isolated code-generation probe only.
 * Not ABI-compatible with QEMU system emulation.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_QEMU_TRANSLATION_BLOCK_H
#define OC_QEMU_TRANSLATION_BLOCK_H
#define CF_PARALLEL 0x00008000
#define CF_NO_GOTO_TB 0x00000200
#define CF_NO_GOTO_PTR 0x00000400
#define TB_JMP_OFFSET_INVALID 0xffff
typedef struct TranslationBlock {
    unsigned cflags;
    unsigned short icount;
    unsigned short jmp_insn_offset[2];
    unsigned short jmp_reset_offset[2];
    unsigned long long jmp_target_addr[2];
    struct { const void *ptr; size_t size; } tc;
} TranslationBlock;
#endif
