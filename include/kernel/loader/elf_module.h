#pragma once

#ifndef ELF_MODULE_H
#define ELF_MODULE_H

#include "elf32.h"
#include "utils/structs.h"
#include "kernel/core/symbols.h"

typedef struct {
    unsigned char* address;
    unsigned int size;
    unsigned int flags;
} elf_loaded_section_t;

typedef struct {
    void* image;
    unsigned int image_size;

    elf_loaded_section_t* sections;
    unsigned int section_count;

    int (*init)(void);
    int (*deinit)(void);
} elf_module_image_t;

int elf_module_load(const void* file, unsigned int file_size, elf_module_image_t* out);

void elf_module_unload(elf_module_image_t* module);

#endif