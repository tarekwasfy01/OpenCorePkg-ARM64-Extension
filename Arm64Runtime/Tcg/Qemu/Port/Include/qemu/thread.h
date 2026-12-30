#ifndef OC_QEMU_THREAD_H
#define OC_QEMU_THREAD_H
/* Single-vCPU prototype. No cross-thread synchronization is provided. */
typedef struct { unsigned held; } QemuMutex;
typedef struct { unsigned held; } QemuRecMutex;
typedef struct { unsigned unused; } QemuCond;
typedef struct { unsigned unused; } QemuSpin;
typedef struct { unsigned unused; } QemuSemaphore;
typedef struct { unsigned unused; } QemuEvent;
typedef struct { unsigned unused; } QemuThread;
#endif
