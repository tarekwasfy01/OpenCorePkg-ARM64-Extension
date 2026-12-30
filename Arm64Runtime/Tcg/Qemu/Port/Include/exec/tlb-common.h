#ifndef OC_QEMU_TLB_COMMON_H
#define OC_QEMU_TLB_COMMON_H
#include_next "exec/tlb-common.h"
typedef struct { CPUTLBDescFast f[16]; } CPUTLB;
typedef struct { CPUTLB tlb; uint32_t icount_decr; bool can_do_io; } CPUNegativeOffsetState;
static inline int mmuidx_to_fast_index(int idx) { return 15 - idx; }
#endif
