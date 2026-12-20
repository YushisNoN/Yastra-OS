#pragma once
#ifndef MODULE_H
#define MODULE_H

#define MODULE_MAX_COUNT 16

#include "utils/structs.h"
#include "kernel/loader/elf_module.h"
#include "kernel/fs/vfs.h"

typedef enum {
    MODULE_UNINITIALIZED,
    MODULE_ACTIVE,
    MODULE_FAILED
} module_state_t;

typedef struct {
    const char* name;
    unsigned int id;
    uint32_t version;
    module_state_t state;

    int (*init)(void);
    int (*deinit)(void);
} kernel_module_t;

typedef struct {
    kernel_module_t module;
    char* name;
    elf_module_image_t elf;
} loaded_module_t;

int module_register(kernel_module_t* module);

int module_load(const char* name);
int module_load_elf(const char* name, uint32_t version, const void* file, unsigned int file_size);
int module_unload(const char* name);

kernel_module_t* module_find(const char* name);
kernel_module_t* module_active_at(unsigned int index);


int module_load_node(const char* name, uint32_t version, vfs_node_t* file);


#endif
