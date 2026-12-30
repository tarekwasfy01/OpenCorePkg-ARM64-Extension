#ifndef OC_QEMU_PLUGIN_H
#define OC_QEMU_PLUGIN_H
/* Plugins are disabled. The enum is needed by TCG load/store declarations. */
enum qemu_plugin_mem_rw {
    QEMU_PLUGIN_MEM_R = 1,
    QEMU_PLUGIN_MEM_W = 2,
    QEMU_PLUGIN_MEM_RW = 3
};
#endif
