#include "print.h"
#include "kernel/core/module.h"

static int demo_init(void) {
    kprintf("[DEMO] Module initialized!\n");
    return 0;
}

static int demo_deinit(void) {
    kprintf("[DEMO] Module unloaded!\n");
    return 0;
}

kernel_module_t demo_module = {
    .name = "demo",
    .version = 1,
    .state = MODULE_UNINITIALIZED,
    .init = demo_init,
    .deinit = demo_deinit
};
