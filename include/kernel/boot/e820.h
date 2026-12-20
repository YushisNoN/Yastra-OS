#ifndef E820_H
#define E820_H

#include "structs.h"

#define E820_MEMORY_AVAILABLE 1
#define E820_MEMORY_RESERVED  2

struct e820_entry {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t attributes;
};

#endif