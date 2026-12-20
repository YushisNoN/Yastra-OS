#pragma once

#define YASTRA_MODULE_MAGIC 0x444F4D59
#define YASTRA_MODULE_ABI_VERSION 1
#define YASTRA_MODULE_IMAGE_LIMIT 4096

#ifndef __ASSEMBLER__

/* Little-endian x86 image. Offsets are relative to the start of this header. */
typedef struct {
    unsigned int magic;
    unsigned int abi_version;
    unsigned int init_offset;
    unsigned int call_offset;
    unsigned int fini_offset;
} module_image_header_t;

typedef struct {
    void (*print)(const char* text);
} module_api_t;

#endif
