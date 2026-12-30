/*
 * Single-threaded, bounded host services for the EFI TCG probe.
 * This arena intentionally retains allocations until the test exits.
 * Unsupported operations trap. Do not use this as a system-mode host.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "qemu/osdep.h"
#include "exec/target_page.h"
#include "tcg/tcg.h"
#include "host/cpuinfo.h"

void *oc_probe_code_buffer;
size_t oc_probe_code_size;
static unsigned char Arena[4 * 1024 * 1024] __attribute__((aligned(16)));
static size_t Used;

void *memset(void *p, int c, size_t n) {
    unsigned char *d = p;
    for (size_t i = 0; i < n; i++) d[i] = (unsigned char)c;
    return p;
}
void *memcpy(void *p, const void *q, size_t n) {
    unsigned char *d = p; const unsigned char *s = q;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return p;
}
void *memmove(void *p, const void *q, size_t n) {
    unsigned char *d = p; const unsigned char *s = q;
    if (d <= s) return memcpy(p, q, n);
    while (n) { n--; d[n] = s[n]; }
    return p;
}
int memcmp(const void *p, const void *q, size_t n) {
    const unsigned char *a = p, *b = q;
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return a[i] - b[i];
    return 0;
}
void *g_malloc(size_t n) {
    if (n > sizeof(Arena) - Used || sizeof(size_t) > sizeof(Arena) - Used - n)
        __builtin_trap();
    size_t off = (Used + sizeof(size_t) + 15) & ~(size_t)15;
    if (off > sizeof(Arena) || n > sizeof(Arena) - off) __builtin_trap();
    *(size_t *)(Arena + off - sizeof(size_t)) = n;
    Used = off + n;
    return Arena + off;
}
void *g_malloc0(size_t n) { void *p = g_malloc(n); return memset(p, 0, n); }
void *g_realloc(void *p, size_t n) {
    if (!p) return g_malloc(n);
    size_t old = *(size_t *)((unsigned char *)p - sizeof(size_t));
    return memcpy(g_malloc(n), p, old < n ? old : n);
}
void g_free(void *p) { (void)p; }

struct _GHashTable {
    unsigned (*hash)(const void *);
    bool (*equal)(const void *, const void *);
    const void *keys[TCG_MAX_TEMPS];
    void *values[TCG_MAX_TEMPS];
    size_t count;
};
unsigned g_int64_hash(const void *p) {
    uint64_t v = *(const uint64_t *)p; return (unsigned)(v ^ (v >> 32));
}
bool g_int64_equal(const void *a, const void *b) {
    return *(const uint64_t *)a == *(const uint64_t *)b;
}
GHashTable *g_hash_table_new(unsigned (*hash)(const void *),
                            bool (*equal)(const void *, const void *)) {
    GHashTable *h = g_malloc0(sizeof(*h)); h->hash = hash; h->equal = equal;
    return h;
}
void *g_hash_table_lookup(GHashTable *h, const void *key) {
    for (size_t i = 0; i < h->count; i++)
        if (h->equal(h->keys[i], key)) return h->values[i];
    return NULL;
}
bool g_hash_table_insert(GHashTable *h, void *key, void *value) {
    for (size_t i = 0; i < h->count; i++) {
        if (h->equal(h->keys[i], key)) { h->values[i] = value; return false; }
    }
    if (h->count == TCG_MAX_TEMPS) __builtin_trap();
    h->keys[h->count] = key; h->values[h->count++] = value; return true;
}
void g_hash_table_remove_all(GHashTable *h) { h->count = 0; }
bool g_once_init_enter(void *p) { return !*(uintptr_t *)p; }
void g_once_init_leave(void *p, uintptr_t v) { *(uintptr_t *)p = v; }

unsigned qemu_icache_linesize = 64;
unsigned qemu_loglevel;
const TargetPageBits target_page = { true, 12, ~(uint64_t)4095 };
void qemu_thread_jit_write(void) {}
void flush_idcache_range(uintptr_t rx, uintptr_t rw, size_t len) {
    (void)rx; (void)rw; (void)len; /* x86 instruction cache is coherent */
}
void tcg_region_init(size_t size, int splitwx, unsigned threads) {
    if (size != oc_probe_code_size || splitwx || threads != 1) __builtin_trap();
    tcg_ctx->code_gen_ptr = oc_probe_code_buffer;
    tcg_ctx->code_gen_highwater = (unsigned char *)oc_probe_code_buffer + size - 1024;
}
void tcg_region_prologue_set(TCGContext *s) { (void)s; }
bool tcg_region_alloc(TCGContext *s) { (void)s; return false; }
void tcg_region_thread_initial_alloc(TCGContext *s) { (void)s; __builtin_trap(); }
void pstrcpy(char *out, int size, const char *in) {
    if (size <= 0) return;
    int i = 0; while (i + 1 < size && in[i]) { out[i] = in[i]; i++; }
    out[i] = 0;
}
/* Logging, overflow recovery and guest MMU operations are unavailable here. */
#define UNAVAILABLE(name) void name(void) { __builtin_trap(); }
void siglongjmp(sigjmp_buf b, int v) { (void)b; (void)v; __builtin_trap(); }
UNAVAILABLE(qemu_log_trylock)
UNAVAILABLE(qemu_log_unlock)
UNAVAILABLE(qemu_log_in_addr_range)
int fprintf(FILE *f, const char *s, ...) { __builtin_trap(); }
int ne_fprintf(FILE *f, const char *s, ...) { __builtin_trap(); }
int snprintf(char *b, size_t n, const char *s, ...) { __builtin_trap(); }
int putc(int c, FILE *f) { __builtin_trap(); }
UNAVAILABLE(disas)
UNAVAILABLE(helper_ldub_mmu)
UNAVAILABLE(helper_ldsb_mmu)
UNAVAILABLE(helper_lduw_mmu)
UNAVAILABLE(helper_ldsw_mmu)
UNAVAILABLE(helper_ldul_mmu)
UNAVAILABLE(helper_ldsl_mmu)
UNAVAILABLE(helper_ldq_mmu)
UNAVAILABLE(helper_ld16_mmu)
UNAVAILABLE(helper_stb_mmu)
UNAVAILABLE(helper_stw_mmu)
UNAVAILABLE(helper_stl_mmu)
UNAVAILABLE(helper_stq_mmu)
UNAVAILABLE(helper_st16_mmu)

unsigned cpuinfo = CPUINFO_ALWAYS | CPUINFO_SSE2;
uint16_t bswap16(uint16_t v) { return __builtin_bswap16(v); }
uint32_t bswap32(uint32_t v) { return __builtin_bswap32(v); }
uint64_t bswap64(uint64_t v) { return __builtin_bswap64(v); }
void mulu64(uint64_t *lo, uint64_t *hi, uint64_t a, uint64_t b) {
    __uint128_t v = (__uint128_t)a * b;
    *lo = v; *hi = v >> 64;
}
void muls64(uint64_t *lo, uint64_t *hi, int64_t a, int64_t b) {
    __int128 v = (__int128)a * b;
    *lo = v; *hi = v >> 64;
}
