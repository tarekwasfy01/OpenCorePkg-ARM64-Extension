/*
 * Minimal freestanding declarations for the single-vCPU EFI TCG probe.
 * Unsupported host facilities are deliberately supplied as fail-stop hooks.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OC_QEMU_OSDEP_H
#define OC_QEMU_OSDEP_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limits.h>
#include <stdarg.h>
#include "qemu/compiler.h"

#define CONFIG_TCG 1
#define CONFIG_INT128_TYPE 1
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#endif
#define DIV_ROUND_UP(n,d) (((n)+(d)-1)/(d))
#define ROUND_UP(n,d) (((n)+(d)-1)&~((d)-1))
#define QEMU_ALIGN_UP(n,a) ROUND_UP(n,a)
#define QEMU_ALIGN_DOWN(n,a) ((n)&~((a)-1))
#define QEMU_ALIGN_PTR_UP(p,n) ((__typeof__(p))ROUND_UP((uintptr_t)(p),(n)))
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#endif
#ifndef MAX
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif
#define g_assert(x) do { if (!(x)) __builtin_trap(); } while (0)
#define assert(x) g_assert(x)
#define g_assert_not_reached() __builtin_trap()
#define g_return_if_fail(x) do { if (!(x)) return; } while (0)
#define G_NORETURN __attribute__((noreturn))
#define G_GNUC_UNUSED __attribute__((unused))
#define G_GNUC_PRINTF(a,b) __attribute__((format(printf,a,b)))
#define G_GNUC_WARN_UNUSED_RESULT __attribute__((warn_unused_result))
#define qemu_build_not_reached() qemu_build_not_reached_always()
#define qemu_build_assert(x) do { if (!(x)) qemu_build_not_reached(); } while (0)
#define G_DEFINE_AUTOPTR_CLEANUP_FUNC(T,F) static inline void oc_cleanup_##T(T **p) { if (*p) F(*p); }
#define g_autoptr(T) __attribute__((cleanup(oc_cleanup_##T))) T *
#define g_new0(t,n) ((t *)g_malloc0(sizeof(t)*(n)))
#define g_try_new0(t,n) g_new0(t,n)
#define g_renew(t,p,n) ((t *)g_realloc(p,sizeof(t)*(n)))
#define NB_MMU_MODES 16
#define PRIx64 "llx"
#define PRIxPTR "llx"
#define PRIlx "lx"

typedef struct TranslationBlock TranslationBlock;
typedef struct CPUState CPUState;
typedef struct CPUArchState CPUArchState;
typedef struct TCGHelperInfo TCGHelperInfo;
typedef struct Error Error;
typedef struct OcEfiFile FILE;
typedef struct _GHashTable GHashTable;
typedef struct _GString GString;
typedef void (*GTraverseFunc)(void *, void *, void *);
typedef void *gpointer;
typedef intptr_t ssize_t;
typedef long long time_t;
struct tm;
typedef unsigned long long sigjmp_buf[32];

void qemu_build_not_reached_always(void) __attribute__((error("unreachable QEMU build path")));
void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
int memcmp(const void *, const void *, size_t);
void *g_malloc(size_t);
void *g_malloc0(size_t);
void *g_realloc(void *, size_t);
void g_free(void *);
unsigned g_int64_hash(const void *);
bool g_int64_equal(const void *, const void *);
GHashTable *g_hash_table_new(unsigned (*)(const void *), bool (*)(const void *, const void *));
void *g_hash_table_lookup(GHashTable *, const void *);
bool g_hash_table_insert(GHashTable *, void *, void *);
void g_hash_table_remove_all(GHashTable *);
bool g_once_init_enter(void *);
void g_once_init_leave(void *, uintptr_t);
int snprintf(char *, size_t, const char *, ...);
int fprintf(FILE *, const char *, ...);
int ne_fprintf(FILE *, const char *, ...);
int putc(int, FILE *);
void qemu_thread_jit_write(void);
void siglongjmp(sigjmp_buf, int) __attribute__((noreturn));
uint16_t bswap16(uint16_t);
uint32_t bswap32(uint32_t);
uint64_t bswap64(uint64_t);
#endif
