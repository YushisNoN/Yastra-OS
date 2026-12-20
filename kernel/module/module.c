#include "kernel/module/module.h"
#include "kernel/boot/fw_cfg.h"
#include "kernel/console.h"
#include "kernel/core/module.h"
#include "kernel/core/symbols.h"
#include "kernel/fs/ramfs.h"
#include "kernel/block.h"
#include "print.h"

#define MODULE_IMAGE_LIMIT 8192U

typedef struct {
    const char* name;
    const char* firmware_key;
    const char* path;
    const char* help;
    unsigned int version;
    vfs_node_t* source;
} module_catalog_entry_t;

static module_catalog_entry_t catalog[] = {
    {"serial", "opt/yastra/serial", "/modules/serial.ko",
     "COM1 console\n  module load serial\n  console serial\n  console vga\n  module unload serial\n",
     CONSOLE_ABI_VERSION, NULL},
    {"ata", "opt/yastra/ata", "/modules/ata.ko",
     "Read-only ATA disk\n  module load ata\n  mount /disk\n  ls /disk\n  umount /disk\n  module unload ata\n",
     BLOCK_ABI_VERSION, NULL},
};

static int string_equal(const char* left, const char* right) {
    while (*left && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

static void copy_string(char* result, unsigned int capacity, const char* text) {
    unsigned int i = 0;
    while (i + 1 < capacity && text[i]) {
        result[i] = text[i];
        i++;
    }
    result[i] = '\0';
}

void module_import_available(void) {
    symbols_init();
    symbol_register("console_register_serial", (unsigned int)console_register_serial);
    symbol_register("console_unregister_serial", (unsigned int)console_unregister_serial);
    symbol_register("block_register", (unsigned int)block_register);
    symbol_register("block_unregister", (unsigned int)block_unregister);

    vfs_node_t* root = ramfs_root();
    if (!ramfs_create_directory(root, "modules")) {
        return;
    }

    unsigned char image[MODULE_IMAGE_LIMIT];
    for (unsigned int i = 0; i < sizeof(catalog) / sizeof(catalog[0]); i++) {
        module_catalog_entry_t* entry = &catalog[i];
        int size = fw_cfg_read_file(entry->firmware_key, image, sizeof(image));
        if (size <= 0) {
            if (size < 0) {
                kprintf("Could not import module %s\n", entry->name);
            }
            continue;
        }
        vfs_node_t* file = vfs_create_path(root, entry->path, VFS_NODE_FILE);
        if (!file || vfs_write(file, 0, image, (unsigned int)size) != size) {
            kprintf("Could not install module %s\n", entry->name);
            continue;
        }
        file->read_only = 1;
        entry->source = file;
    }
}

int module_load_available(const char* identifier) {
    vfs_node_t* source = vfs_lookup_path(ramfs_root(), identifier);
    for (unsigned int i = 0; i < sizeof(catalog) / sizeof(catalog[0]); i++) {
        module_catalog_entry_t* entry = &catalog[i];
        if (!entry->source || (entry->source != source && !string_equal(identifier, entry->name))) {
            continue;
        }
        if (module_find(entry->name)) {
            return MODULE_ALREADY_LOADED;
        }
        return module_load_node(entry->name, entry->version, entry->source) == 0
                   ? MODULE_OK : MODULE_INVALID_IMAGE;
    }
    return MODULE_UNAVAILABLE;
}

int module_unload_available(const char* name) {
    return module_unload(name);
}

int module_get_info(unsigned int operation, unsigned int index, module_info_t* info) {
    *info = (module_info_t){0};
    if (operation == MODULE_ACTIVE_INFO) {
        const kernel_module_t* module = module_active_at(index);
        if (!module) {
            return 0;
        }
        info->id = module->id;
        info->version = module->version;
        copy_string(info->name, sizeof(info->name), module->name);
        return 1;
    }

    for (unsigned int i = 0; i < sizeof(catalog) / sizeof(catalog[0]); i++) {
        const module_catalog_entry_t* entry = &catalog[i];
        if (!entry->source || index-- != 0) {
            continue;
        }
        const kernel_module_t* module = module_find(entry->name);
        if (module && module->state == MODULE_ACTIVE) {
            info->id = module->id;
        }
        info->version = entry->version;
        copy_string(info->name, sizeof(info->name), entry->name);
        copy_string(info->path, sizeof(info->path), entry->path);
        copy_string(info->help, sizeof(info->help), entry->help);
        return 1;
    }
    return 0;
}
