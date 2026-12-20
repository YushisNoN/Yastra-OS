#ifndef VMM_H
#define VMM_H

#include "structs.h"

#define VMA_READ    0x01
#define VMA_WRITE   0x02

struct vma {
    unsigned int start;
    unsigned int end;
    unsigned int flags;

    struct vma* next;
};

int vmm_add_region(unsigned int start, unsigned int end, unsigned int flags);
struct vma* vmm_find_region(unsigned int address);

int vmm_handle_page_fault(unsigned int fault_address, unsigned int error_code);
int vmm_remove_region(unsigned int start);
#endif