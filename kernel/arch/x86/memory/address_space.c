#include "memory/address_space.h"
#include "memory/paging.h"
#include "memory/pmm.h"

int address_space_create(address_space_t* address_space) {

    if(!address_space) {
        return -1;
    }

    unsigned int page_directory_physical = pmm_alloc_page();
    if(!page_directory_physical) {
        return -1;
    }

    unsigned int* new_page_directory = (unsigned int*)paging_map_temporary(page_directory_physical);
    
    if(!new_page_directory) {
        pmm_free_page(page_directory_physical);
        return -1;
    }
    
    for(unsigned int i = 0; i < 1024; i++) {
        new_page_directory[i] = 0;
    }

    unsigned int* current_page_directory = (unsigned int*)PAGE_DIRECTORY;
    for(unsigned int i = 768; i < 1023; i++) {
        new_page_directory[i] = current_page_directory[i];
    }

    new_page_directory[1023] = page_directory_physical | PAGE_PRESENT | PAGE_WRITABLE;
    paging_unmap_temporary();
    address_space->page_directory_physical = page_directory_physical;
    return 0;
}

void address_space_switch(address_space_t* address_space) {
    if(!address_space) {
        return;
    }
    paging_switch_directory(address_space->page_directory_physical);
}

int address_space_map_page(
    address_space_t* address_space, 
    unsigned int virtual_address, 
    unsigned int physical_address, 
    unsigned int flags) {
    
    if(!address_space) {
        return -1;
    }

    if(virtual_address & (PAGE_SIZE - 1) || physical_address & (PAGE_SIZE - 1)) {
        return -1;
    }


    unsigned int pde = (virtual_address >> 22) & 0x3FF;
    unsigned int pte = (virtual_address >> 12) & 0x3FF;

    unsigned int* page_directory = (unsigned int*)paging_map_temporary(address_space->page_directory_physical);
    if(!page_directory) {
        return -1;
    }

    unsigned int pde_entry = page_directory[pde];
    if(!(pde_entry & PAGE_PRESENT)) {
        paging_unmap_temporary();
        unsigned int page_table_physical = pmm_alloc_page();
        if(!page_table_physical) {
            return -1;
        }
        unsigned int* page_table = (unsigned int*)paging_map_temporary(page_table_physical);
        if(!page_table) {
            pmm_free_page(page_table_physical);
            return -1;
        }
        for(unsigned int i = 0; i < 1024; i++) {
            page_table[i] = 0;
        }
        paging_unmap_temporary();
        page_directory = (unsigned int*)paging_map_temporary(address_space->page_directory_physical);
        if(!page_directory) {
            pmm_free_page(page_table_physical);
            return -1;
        }
        page_directory[pde] = page_table_physical | PAGE_PRESENT | PAGE_WRITABLE;
        if(flags & PAGE_USER) {
            page_directory[pde] |= PAGE_USER;
        }
        paging_unmap_temporary();
        pde_entry = page_table_physical | PAGE_PRESENT | PAGE_WRITABLE;
    } else {
        page_directory[pde] = page_directory[pde] | PAGE_WRITABLE;
        if(flags & PAGE_USER) {
            page_directory[pde] |= PAGE_USER;
        }
        paging_unmap_temporary();
    }
    unsigned int page_table_physical = pde_entry & 0xFFFFF000;
    unsigned int* page_table = (unsigned int*)paging_map_temporary(page_table_physical);
    if(!page_table) {
        return -1;
    }
    if(page_table[pte] & PAGE_PRESENT) {
        paging_unmap_temporary();
        return -1;
    }
    page_table[pte] = physical_address | flags | PAGE_PRESENT;
    paging_unmap_temporary();
    return 0;
}

int address_space_unmap_page(address_space_t* address_space,unsigned int virtual_address) {
    if (!address_space) {
        return -1;
    }

    if (virtual_address & (PAGE_SIZE - 1)) {
        return -1;
    }

    // only User Space
    if (virtual_address >= 0xC0000000) {
        return -1;
    }

    unsigned int pde = (virtual_address >> 22) & 0x3FF;
    unsigned int pte = (virtual_address >> 12) & 0x3FF;

    unsigned int* page_directory = (unsigned int*)paging_map_temporary(address_space->page_directory_physical);

    if (!page_directory) {
        return -1;
    }

    unsigned int pde_entry = page_directory[pde];

    if (!(pde_entry & PAGE_PRESENT)) {
        paging_unmap_temporary();
        return -1;
    }

    unsigned int page_table_physical =pde_entry & 0xFFFFF000;
    paging_unmap_temporary();

    unsigned int* page_table = (unsigned int*)paging_map_temporary(page_table_physical);

    if (!page_table) {
        return -1;
    }

    if (!(page_table[pte] & PAGE_PRESENT)) {
        paging_unmap_temporary();
        return -1;
    }
    page_table[pte] = 0;

    int empty = 1;

    for (unsigned int i = 0; i < 1024; i++) {
        if (page_table[i] & PAGE_PRESENT) {
            empty = 0;
            break;
        }
    }

    paging_unmap_temporary();

    if (empty) {
        page_directory =(unsigned int*)paging_map_temporary(address_space->page_directory_physical);
        if (!page_directory) {
            return -1;
        }
        page_directory[pde] = 0;
        paging_unmap_temporary();
        pmm_free_page(page_table_physical);
    }

    unsigned int current_cr3;

    __asm__ volatile("mov %%cr3, %0": "=r"(current_cr3));

    if (current_cr3 == address_space->page_directory_physical) {
        __asm__ volatile("invlpg (%0)":: "r"(virtual_address): "memory");
    }

    return 0;
}

int address_space_destroy(address_space_t* address_space) {
    if(!address_space || !address_space->page_directory_physical) {
        return -1;
    }

    unsigned int current_cr3;
    __asm__ volatile("mov %%cr3, %0": "=r"(current_cr3));
    if(current_cr3 == address_space->page_directory_physical) {
        return -1;
    }
    for(unsigned int pde = 0; pde < 768; pde++) {
        unsigned int* page_directory = (unsigned int*)paging_map_temporary(address_space->page_directory_physical);
        if(!page_directory) {
            return -1;
        }
        unsigned int pde_entry = page_directory[pde];
        if(!(pde_entry & PAGE_PRESENT)) {
            paging_unmap_temporary();
            continue;
        }
        unsigned int page_table_physical = pde_entry & 0xFFFFF000;
        page_directory[pde] = 0;
        paging_unmap_temporary();
        pmm_free_page(page_table_physical);
    }
    unsigned int page_directory_physical = address_space->page_directory_physical;
    pmm_free_page(page_directory_physical);
    address_space->page_directory_physical = 0;
    return 0;
}

int address_space_update_page_flags(address_space_t* address_space, unsigned int virtual_address, unsigned int flags) {
    if (!address_space ||(virtual_address & (PAGE_SIZE - 1))) {
        return -1;
    }

    unsigned int pde = (virtual_address >> 22) & 0x3FF;
    unsigned int pte = (virtual_address >> 12) & 0x3FF;

    unsigned int* page_directory = (unsigned int*)paging_map_temporary(address_space->page_directory_physical);

    if (!page_directory) {
        return -1;
    }

    unsigned int pde_entry = page_directory[pde];

    paging_unmap_temporary();

    if (!(pde_entry & PAGE_PRESENT)) {
        return -1;
    }

    unsigned int page_table_physical = pde_entry & 0xFFFFF000;

    unsigned int* page_table = (unsigned int*)paging_map_temporary(page_table_physical);

    if (!page_table) {
        return -1;
    }

    if (!(page_table[pte] & PAGE_PRESENT)) {
        paging_unmap_temporary();
        return -1;
    }

    page_table[pte] |= flags | PAGE_USER;

    paging_unmap_temporary();

    unsigned int current_cr3;
    __asm__ volatile("mov %%cr3, %0": "=r"(current_cr3));

    if (current_cr3 == address_space->page_directory_physical) {
        __asm__ volatile("invlpg (%0)":: "r"(virtual_address): "memory");
    }

    return 0;
}