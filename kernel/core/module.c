#include "kernel/core/module.h"
#include "memory/heap.h"
#include "print.h"
#include "kernel/fs/vfs.h"
#include "kernel/fs/ramfs.h"


static kernel_module_t* modules[MODULE_MAX_COUNT];
static loaded_module_t* loaded_modules[MODULE_MAX_COUNT];

static unsigned int module_count = 0;

static int module_name_equals(const char* a, const char* b) {
    if (!a || !b) return 0;

    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }

    return *a == *b;
}

static loaded_module_t* find_loaded(kernel_module_t* module) {
    for (unsigned int i = 0; i < module_count; i++) {
        if (loaded_modules[i] &&
            &loaded_modules[i]->module == module) {
            return loaded_modules[i];
        }
    }

    return 0;
}

kernel_module_t* module_find(const char* name) {
    if (!name) return 0;

    for (unsigned int i = 0; i < module_count; i++) {
        if (module_name_equals(modules[i]->name, name))
            return modules[i];
    }

    return 0;
}

int module_register(kernel_module_t* module) {
    if (!module || !module->name || !module->init)
        return -1;

    if (module_count >= MODULE_MAX_COUNT ||
        module_find(module->name))
        return -1;

    module->state = MODULE_UNINITIALIZED;
    modules[module_count] = module;
    loaded_modules[module_count] = 0;
    module_count++;

    return 0;
}

int module_load(const char* name) {
    kernel_module_t* module = module_find(name);

    if (!module) return -1;
    if (module->state == MODULE_ACTIVE) return 0;
    if (module->state == MODULE_FAILED) return -1;

    if (module->init() != 0) {
        module->state = MODULE_FAILED;
        return -1;
    }

    module->state = MODULE_ACTIVE;
    return 0;
}

int module_load_elf(const char* name, uint32_t version, const void* file, unsigned int file_size) {
    if (!name || !file || module_find(name) ||
        module_count >= MODULE_MAX_COUNT)
        return -1;

    loaded_module_t* loaded = kmalloc(sizeof(loaded_module_t));
    if (!loaded) return -1;

    unsigned int length = 0;
    while (name[length]) length++;

    loaded->name = kmalloc(length + 1);
    if (!loaded->name) {
        kfree(loaded);
        return -1;
    }

    for (unsigned int i = 0; i <= length; i++)
        loaded->name[i] = name[i];

    if (!elf_module_load(file, file_size, &loaded->elf)) {
        kfree(loaded->name);
        kfree(loaded);
        return -1;
    }

    loaded->module.name = loaded->name;
    loaded->module.version = version;
    loaded->module.state = MODULE_UNINITIALIZED;
    loaded->module.init = loaded->elf.init;
    loaded->module.deinit = loaded->elf.deinit;

    if (module_register(&loaded->module) != 0) {
        elf_module_unload(&loaded->elf);
        kfree(loaded->name);
        kfree(loaded);
        return -1;
    }

    loaded_modules[module_count - 1] = loaded;

    if (module_load(name) != 0) {
        module_count--;
        modules[module_count] = 0;
        loaded_modules[module_count] = 0;

        elf_module_unload(&loaded->elf);
        kfree(loaded->name);
        kfree(loaded);
        return -1;
    }

    return 0;
}

int module_unload(const char* name) {
    kernel_module_t* module = module_find(name);

    if (!module || module->state != MODULE_ACTIVE)
        return -1;

    if (module->deinit && module->deinit() != 0)
        return -1;

    loaded_module_t* loaded = find_loaded(module);

    if (!loaded) {
        module->state = MODULE_UNINITIALIZED;
        return 0;
    }

    unsigned int index = 0;

    while (index < module_count && modules[index] != module)
        index++;

    if (index == module_count)
        return -1;

    elf_module_unload(&loaded->elf);
    kfree(loaded->name);
    kfree(loaded);

    for (unsigned int i = index; i + 1 < module_count; i++) {
        modules[i] = modules[i + 1];
        loaded_modules[i] = loaded_modules[i + 1];
    }

    module_count--;
    modules[module_count] = 0;
    loaded_modules[module_count] = 0;

    return 0;
}

int module_initialize_all(void) {
    int result = 0;

    for (unsigned int i = 0; i < module_count; i++) {
        if (module_load(modules[i]->name) != 0)
            result = -1;
    }

    return result;
}

void module_list(void) {
    kprintf("\n--- Kernel modules ---\n");

    for (unsigned int i = 0; i < module_count; i++) {
        kernel_module_t* module = modules[i];

        const char* state = "UNINITIALIZED";

        if (module->state == MODULE_ACTIVE)
            state = "ACTIVE";
        else if (module->state == MODULE_FAILED)
            state = "FAILED";

        kprintf("%s v%u: %s\n",
                module->name, module->version, state);
    }

    kprintf("Total: %u\n", module_count);
}

int module_load_file(const char* name, uint32_t version, const char* path) {
    if (!name || !path) {
        kprintf("[ELF] Invalid arguments\n");
        return -1;
    }

    vfs_node_t* root = ramfs_root();
    kprintf("[ELF] RAMFS root: %u\n", root);

    vfs_node_t* file = vfs_lookup_path(root, path);

    if (!file) {
        kprintf("[ELF] File not found: %s\n", path);
        return -1;
    }

    kprintf("[ELF] File found, type=%u size=%u\n",
            file->type, file->size);

    if (file->type != VFS_NODE_FILE || file->size == 0)
        return -1;

    void* buffer = kmalloc(file->size);
    if (!buffer) {
        kprintf("[ELF] Buffer allocation failed\n");
        return -1;
    }

    int bytes_read = vfs_read(file, 0, buffer, file->size);

    kprintf("[ELF] Read: %d / %u\n", bytes_read, file->size);

    if (bytes_read < 0 || (unsigned int)bytes_read != file->size) {
        kfree(buffer);
        return -1;
    }
    kprintf("[ELF] kprintf address: %u\n", symbol_find("kprintf"));
    int result = module_load_elf(name, version, buffer, file->size);

    kprintf("[ELF] Loader result: %d\n", result);

    kfree(buffer);
    return result;
}