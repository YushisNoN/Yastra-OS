#pragma once
#ifndef PMM_H
#define PMM_H

#define PAGE_SIZE       4096
#define PHYSICAL_LIMIT  0x100000000ULL


#include "structs.h"
#include "boot/boot_info.h"
#include "boot/e820.h"




int pmm_init(struct boot_info* info);
unsigned int pmm_alloc_page(void);
void pmm_free_page(unsigned int address);
void bitmap_set(uint32_t page);
void bitmap_clear(uint32_t page);

unsigned int find_bitmap_region(struct boot_info* info, unsigned int size);


unsigned int pmm_get_free_page_count(void);
#endif