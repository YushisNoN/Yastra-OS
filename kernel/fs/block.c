#include "kernel/block.h"
#include "uapi/syscall.h"

static const block_driver_t* device;
static int claimed;

int block_register(const block_driver_t* driver) {
    if (device || !driver || driver->abi_version != BLOCK_ABI_VERSION ||
        !driver->sectors || !driver->read_sector) {
        return MODULE_UNAVAILABLE;
    }
    device = driver;
    return MODULE_OK;
}

int block_unregister(const block_driver_t* driver) {
    if (!device || driver != device) {
        return MODULE_UNAVAILABLE;
    }
    if (claimed) {
        return MODULE_BUSY;
    }
    device = 0;
    return MODULE_OK;
}

const block_driver_t* block_acquire(void) {
    if (!device || claimed) {
        return 0;
    }
    claimed = 1;
    return device;
}

void block_release(void) {
    claimed = 0;
}
