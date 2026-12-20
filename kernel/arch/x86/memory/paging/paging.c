#include "memory/paging.h"
#include "memory/pmm.h"
#include "print.h"

unsigned int cr0;

void paging_init(void) {

    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x00010000;
    __asm__ volatile("mov %0, %%cr0" :: "r"(cr0): "memory");

    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));

    if(cr0 & 0x00010000) {
        kprintf("[PAGING] CR0.WP enabled\n");
    } else {
        kprintf("[PAGING] CR0.WP disabled\n");
    }

    unsigned int* page_directory = (unsigned int*)PAGE_DIRECTORY;

    if(page_directory[1023] & PAGE_PRESENT) {
        kprintf("[PAGING] Recursive mapping OK\n");
    } else {
        kprintf("[PAGING] Recursive mapping FAILED\n");
    }

}

static unsigned int* paging_get_page_table(unsigned int index, int create) {

    if (index >= 1023)
    {
        return 0;
    }
    unsigned int* page_directory = (unsigned int*)PAGE_DIRECTORY;

    if(!(page_directory[index] & PAGE_PRESENT)) {
        if(!create) {
            return 0;
        }
        unsigned int table_address = pmm_alloc_page();
        if(!table_address) {
            return 0;
        }

        page_directory[index] = table_address | PAGE_PRESENT | PAGE_WRITABLE;
        __asm__ volatile("invlpg (%0)" :: "r"(PAGE_TABLES + index * PAGE_SIZE): "memory");

        unsigned int* table = (unsigned int*)(PAGE_TABLES + index * PAGE_SIZE);
        for (unsigned int i = 0; i < 1024; i++)
        {
            table[i] = 0;
        }

    }
    return (unsigned int*)(PAGE_TABLES + index * PAGE_SIZE);
}

int paging_map_page(unsigned int virtual_address, unsigned int physical_address, unsigned int flags) {
    
    if ((virtual_address & (PAGE_SIZE - 1)) || (physical_address & (PAGE_SIZE - 1)))
    {
        return -1;
    }

    unsigned int pde = (virtual_address >> 22) & 0x3FF;
    unsigned int pte = (virtual_address >> 12) & 0x3FF;

    if (pde == 1023){
        return -1;
    } 

    unsigned int* table = paging_get_page_table(pde, 1);
    if (!table) {
        return -1;
    }

    if ((flags & PAGE_USER) && virtual_address >= 0xC0000000) {
        return -1;
    }

    if (flags & PAGE_USER) {
        unsigned int* page_directory = (unsigned int*)PAGE_DIRECTORY;
        page_directory[pde] |= PAGE_USER;
    }

    if (table[pte] & PAGE_PRESENT)
    {
        return -1;
    }

    table[pte] = physical_address | flags | PAGE_PRESENT;
    __asm__ volatile("invlpg (%0)" :: "r"(virtual_address): "memory");
    return 0;
}

int paging_unmap_page(unsigned int virtual_address) {
    if(virtual_address & (PAGE_SIZE - 1)) {
        return -1;
    }

    unsigned int pde = (virtual_address >> 22) & 0x3FF;
    unsigned int pte = (virtual_address >> 12) & 0x3FF;

    unsigned int* table = paging_get_page_table(pde, 0);
    if(!table) {
        return -1;
    }

    if(!(table[pte] & PAGE_PRESENT)) {
        return -1;
    }
    table[pte] = 0;
    unsigned int entry = 1;
    for(unsigned int i = 0; i < 1024; i++) {
        if(table[i] & PAGE_PRESENT) {
            entry = 0;
            break;
        }
    }
    __asm__ volatile("invlpg (%0)" :: "r"(virtual_address): "memory");

    if(entry && pde != 0 && pde != 768 && pde != ((TEMP_MAPPING_ADDRESS >> 22) & 0x3FF)) {
        unsigned int* page_directory = (unsigned int*)PAGE_DIRECTORY;
        unsigned int table_physical = page_directory[pde] & 0xFFFFF000;
        if(table_physical == 0) {
            return -1;
        }
        page_directory[pde] = 0;
        unsigned int table_virtual = PAGE_TABLES + pde * PAGE_SIZE;
        __asm__ volatile("invlpg (%0)" :: "r"(table_virtual): "memory");
        pmm_free_page(table_physical);
    }
    return 0;
}

unsigned int paging_get_physical_address(unsigned int virtual_address) {

    unsigned int pde = (virtual_address >> 22) & 0x3FF;
    unsigned int pte = (virtual_address >> 12) & 0x3FF;

    unsigned int* table = paging_get_page_table(pde, 0);
    if(!table) {
        return 0xFFFFFFFF;
    }
    unsigned int entry = table[pte];
    if (!(entry & PAGE_PRESENT))
    {
        return 0xFFFFFFFF;
    }
    unsigned int physical_address = (entry & 0xFFFFF000) | (virtual_address & 0xFFF);
    return physical_address;
}

int paging_user_range(unsigned int address, unsigned int size, int writable) {
    const unsigned int user_limit = 0xC0000000;
    if (!size) {
        return 1;
    }
    if (!address || address >= user_limit || size > user_limit - address) {
        return 0;
    }

    unsigned int required = PAGE_PRESENT | PAGE_USER;
    if (writable) {
        required |= PAGE_WRITABLE;
    }
    const unsigned int* directory = (const unsigned int*)PAGE_DIRECTORY;
    unsigned int last = address + size - 1;
    for (unsigned int page = address & ~(PAGE_SIZE - 1); page <= last; page += PAGE_SIZE) {
        unsigned int pde = page >> 22;
        if ((directory[pde] & required) != required) {
            return 0;
        }
        const unsigned int* table = (const unsigned int*)(PAGE_TABLES + pde * PAGE_SIZE);
        if ((table[(page >> 12) & 0x3FF] & required) != required) {
            return 0;
        }
    }
    return 1;
}

int paging_protect_page(unsigned int virtual_address, unsigned int flags) {
    if(virtual_address & (PAGE_SIZE - 1)) {
        return -1;
    }

    unsigned int pde = (virtual_address >> 22) & 0x3FF;
    unsigned int pte = (virtual_address >> 12) & 0x3FF;
    unsigned int* page_table = paging_get_page_table(pde, 0);

    if(!page_table) {
        return -1;
    }
    unsigned int entry = page_table[pte];
    if(!(entry & PAGE_PRESENT)) {
        return -1;
    }

    if(flags & PAGE_USER) {
        unsigned int* page_directory = (unsigned int*)PAGE_DIRECTORY;
        page_directory[pde] |= PAGE_USER;
    }
    page_table[pte] = (entry & 0xFFFFF000) |(flags & (PAGE_WRITABLE | PAGE_USER)) | PAGE_PRESENT;
    __asm__ volatile("invlpg (%0)" :: "r"(virtual_address) : "memory");
    return 0;

}

static int temporary_mapping_active = 0;
void* paging_map_temporary(unsigned int physical_address) {
    if(temporary_mapping_active) {
        return 0;
    }
    if(physical_address & (PAGE_SIZE - 1)) {
        return 0;
    }

    if(paging_map_page(TEMP_MAPPING_ADDRESS, physical_address, PAGE_WRITABLE) != 0) {
        return 0;
    }
    temporary_mapping_active = 1;
    return (void*)TEMP_MAPPING_ADDRESS;
}

int paging_unmap_temporary(void) {
    if(!temporary_mapping_active) {
        return -1;
    }
    if(paging_unmap_page(TEMP_MAPPING_ADDRESS) != 0) {
        return -1;
    }
    temporary_mapping_active = 0;
    return 0;
}

void paging_switch_directory(unsigned int physical_address) {
    if(physical_address & (PAGE_SIZE - 1)) {
        return;
    }
    __asm__ volatile("mov %0, %%cr3" :: "r"(physical_address): "memory");
}
