#pragma once
#ifndef PAGING_H
#define PAGING_H

#include "structs.h"

#define PAGE_PRESENT            0x001
#define PAGE_WRITABLE           0x002
#define PAGE_USER               0x004

#define PAGE_DIRECTORY          0xFFFFF000
#define PAGE_TABLES             0xFFC00000
#define TEMP_MAPPING_BASE       0xC0400000
#define PMM_BITMAP_VIRTUAL_BASE 0xFF800000
#define TEMP_MAPPING_ADDRESS    0xFFBFF000

void paging_init(void);

int paging_map_page(unsigned int virtual_address,unsigned int physical_address,unsigned int flags);

int paging_unmap_page(unsigned int virtual_address);

unsigned int paging_get_physical_address(unsigned int virtual_address);
int paging_user_range(unsigned int address, unsigned int size, int writable);

int paging_protect_page(unsigned int virtual_address, unsigned int flags);

void* paging_map_temporary(unsigned int physical_address);
int paging_unmap_temporary(void);
void paging_switch_directory(unsigned int physical_address);

#endif
