#include "print.h"

int module_init(void) {
    kprintf("[DEMO] Dynamic module initialized!\n");
    return 0;
}

int module_deinit(void) {
    kprintf("[DEMO] Dynamic module unloaded!\n");
    return 0;
}