#include "kernel/module/module.h"
#include "kernel/boot/fw_cfg.h"
#include "kernel/console.h"
#include "kernel/core/module.h"
#include "kernel/core/symbols.h"
#include "kernel/fs/ramfs.h"
#include "print.h"

#define SERIAL_MODULE_IMAGE_LIMIT 8192U

static const char serial_name[] = "serial";
static vfs_node_t* serial_source;

void module_import_serial(void) {
    unsigned char image[SERIAL_MODULE_IMAGE_LIMIT];
    int size = fw_cfg_read_file("opt/yastra/serial", image, sizeof(image));
    if (size <= 0) {
        if (size < 0) {
            kprintf("Serial module: invalid fw_cfg item\n");
        }
        return;
    }

    vfs_node_t* directory = ramfs_create_directory(ramfs_root(), "modules");
    if (!directory) {
        return;
    }
    vfs_node_t* file = ramfs_create_file(directory, "serial.ko");
    if (!file || vfs_write(file, 0, image, (unsigned int)size) != size) {
        kprintf("Serial module: could not install /modules/serial.ko\n");
        return;
    }

    symbols_init();
    symbol_register("console_register_serial", (unsigned int)console_register_serial);
    symbol_register("console_unregister_serial", (unsigned int)console_unregister_serial);
    file->read_only = 1;
    serial_source = file;
}

int module_load_serial(vfs_node_t* source) {
    if (!source || source != serial_source) {
        return MODULE_UNAVAILABLE;
    }
    if (module_find(serial_name)) {
        return MODULE_ALREADY_LOADED;
    }
    if (module_load_node(serial_name, CONSOLE_ABI_VERSION, source) != 0) {
        return MODULE_INVALID_IMAGE;
    }
    return MODULE_OK;
}

int module_unload_serial(void) {
    return module_unload(serial_name);
}
