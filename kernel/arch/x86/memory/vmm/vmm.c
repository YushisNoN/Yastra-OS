#include "memory/vmm.h"
#include "memory/pmm.h"
#include "memory/paging.h"
#include "memory/heap.h"
#include "string.h"
#include "kernel/print.h"
static struct vma* vma_list = 0;


struct vma* vmm_find_region(unsigned int address) {
    struct vma* current = vma_list;
    while(current) {
        if(address >= current->start && address < current->end) {
            return current;
        }
        current = current->next;
    }
    return 0;
}

int vmm_add_region(unsigned int start, unsigned int end, unsigned int flags) {
    if(start >= end) {
        return -1;
    }

    if((start & (PAGE_SIZE - 1)) || (end & (PAGE_SIZE -1))) {
        return -1;
    }

    if(flags & ~(VMA_READ | VMA_WRITE)) {
        return -1;
    }
    struct vma* current = vma_list;
    while(current) {
        if(start < current->end && end > current->start) {
            return -1;
        }
        current = current->next;
    }

    struct vma* region = kmalloc(sizeof(struct vma));
    if(!region) {
        return -1;
    }
    region->start = start;
    region->end = end;
    region->flags = flags;

    region->next = vma_list;
    vma_list = region;

    return 0;
}


int vmm_handle_page_fault(unsigned int fault_address, unsigned int error_code) {
    if(error_code & 0x1) {
        return -1;
    }

    if(error_code & (1 << 2)) {
        return -1;
    }

    struct vma* region = vmm_find_region(fault_address);

    if(!region) {
        return -1;
    }

    if(error_code & (1 << 1)) {
        // Запись
        if(!(region->flags & VMA_WRITE)) {
            return -1;
        }
    } else {
        // Чтение
        if(!(region->flags & VMA_READ)) {
            return -1;
        }
    }

    unsigned int physical_address = pmm_alloc_page();

    if(!physical_address) {
        return -1;
    }

    unsigned int virtual_address = fault_address & 0xFFFFF000;

    unsigned int page_flags = 0;

    if(region->flags & VMA_WRITE) {
        page_flags |= PAGE_WRITABLE;
    }

    if(paging_map_page(virtual_address, physical_address, page_flags) != 0) {
        pmm_free_page(physical_address);
        return -1;
    }

    memset((void*)virtual_address, 0, PAGE_SIZE);

    return 0;

}

int vmm_remove_region(unsigned int start) {
    struct vma* current = vma_list;
    struct vma* prev = 0;

    while(current) {
        if(current->start == start) {
            break;
        }
        prev = current;
        current = current->next;
    }
    if(!current) {
        return -1;
    }
    for(unsigned int address = current->start; address < current->end; address += PAGE_SIZE) {
        unsigned int physical_address = paging_get_physical_address(address);

        if(physical_address == 0xFFFFFFFF) {
            continue;
        }

        if(paging_unmap_page(address) != 0) {
            return -1;
        }

       // kprintf("Physical address: %u\n", physical_address);
        //kprintf("Free pages before: %u\n", pmm_get_free_page_count());

        pmm_free_page(physical_address);

        //kprintf("Free pages after: %u\n", pmm_get_free_page_count());
    }

    if(prev) {
        prev->next = current->next;
    } else {
        vma_list = current->next;
    }

    kfree(current);
    return 0;
}