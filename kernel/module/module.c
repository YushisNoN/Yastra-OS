#include "kernel/module/module.h"
#include "kernel/module/abi.h"
#include "kernel/boot/fw_cfg.h"
#include "kernel/fs/ramfs.h"
#include "memory/heap.h"
#include "print.h"

typedef int (*module_init_fn)(const module_api_t* api);
typedef void (*module_operation_fn)(const module_api_t* api);

static vfs_node_t* module_source;
static unsigned char* loaded_image;
static module_operation_fn loaded_call;
static module_operation_fn loaded_fini;
static unsigned int module_users;

static const module_api_t kernel_api = { .print = video_print };

void module_import_demo(void) {
    unsigned char image[YASTRA_MODULE_IMAGE_LIMIT];
    int size = fw_cfg_read_file("opt/yastra/hello", image, sizeof(image));
    if (size <= 0) {
        if (size < 0) {
            kprintf("Module import: invalid fw_cfg item\n");
        }
        return;
    }

    vfs_node_t* directory = ramfs_create_directory(ramfs_root(), "modules");
    if (!directory) {
        return;
    }
    vfs_node_t* file = ramfs_create_file(directory, "hello.mod");
    if (vfs_write(file, 0, image, (unsigned int)size) == size) {
        file->read_only = 1;
        module_source = file;
    }
}

static int valid_entry(unsigned int offset, unsigned int size) {
    return offset >= sizeof(module_image_header_t) && offset < size;
}

int hello_module_load(vfs_node_t* source) {
    if (!source || source != module_source) {
        return MODULE_UNAVAILABLE;
    }
    if (loaded_image) {
        return MODULE_ALREADY_LOADED;
    }

    unsigned int size = source->size;
    module_image_header_t header;
    if (size <= sizeof(header) || size > YASTRA_MODULE_IMAGE_LIMIT ||
        vfs_read(source, 0, &header, sizeof(header)) != sizeof(header) ||
        header.magic != YASTRA_MODULE_MAGIC || header.abi_version != YASTRA_MODULE_ABI_VERSION ||
        !valid_entry(header.init_offset, size) || !valid_entry(header.call_offset, size) ||
        !valid_entry(header.fini_offset, size)) {
        return MODULE_INVALID_IMAGE;
    }

    unsigned char* image = kmalloc(size);
    if (!image) {
        return MODULE_UNAVAILABLE;
    }
    if (vfs_read(source, 0, image, size) != (int)size ||
        ((module_init_fn)(image + header.init_offset))(&kernel_api) != 0) {
        kfree(image);
        return MODULE_INVALID_IMAGE;
    }

    loaded_image = image;
    loaded_call = (module_operation_fn)(image + header.call_offset);
    loaded_fini = (module_operation_fn)(image + header.fini_offset);
    return MODULE_OK;
}

int hello_module_unload(void) {
    if (!loaded_image) {
        return MODULE_UNAVAILABLE;
    }
    if (module_users) {
        return MODULE_BUSY;
    }
    loaded_fini(&kernel_api);
    kfree(loaded_image);
    loaded_image = NULL;
    loaded_call = NULL;
    loaded_fini = NULL;
    return MODULE_OK;
}

int module_acquire(int* handle) {
    if (!loaded_image || *handle) {
        return MODULE_UNAVAILABLE;
    }
    *handle = 1;
    module_users++;
    return MODULE_OK;
}

int module_release(int* handle) {
    if (!*handle) {
        return MODULE_UNAVAILABLE;
    }
    *handle = 0;
    module_users--;
    return MODULE_OK;
}

int module_call(int handle) {
    if (!handle || !loaded_call) {
        return MODULE_UNAVAILABLE;
    }
    loaded_call(&kernel_api);
    return MODULE_OK;
}
