#ifndef BOOT_INFO_H
#define BOOT_INFO_H

#include "structs.h"

struct boot_info {
    uint32_t memory_map_address;
    uint32_t memory_map_count;
};

extern struct boot_info boot_info;

#endif