#include "kernel/process/process.h"
#include "kernel/process/scheduler.h"
#include "kernel/process/context.h"
#include "kernel/loader/elf.h"
#include "kernel/gdt/tss.h"
#include "kernel/module/module.h"
#include "memory/pmm.h"
#include "memory/paging.h"
#include "memory/heap.h"
#include "memory/vmm.h"
#include "string.h"


extern void process_start(void);
extern void process_start_user(void);

process_t *current_process = NULL;
process_t* pending_destroy = NULL;
static unsigned int next_pid = 1;

static void idle_main(void) {
    while(1) {
        __asm__ volatile("sti; hlt");
    }
}

process_t *process_create(unsigned int entry_point) {
    process_t *process = kmalloc(sizeof(process_t));
    if (!process) {
        return NULL;
    }
    memset(process, 0, sizeof(process_t));

    if(address_space_create(&process->address_space) != 0) {
        kfree(process);
        return NULL;
    }

    if(address_space_map_page(&process->address_space, 0x8000, 0x8000, PAGE_WRITABLE) != 0) {
        address_space_destroy(&process->address_space);
        kfree(process);
        return NULL;
    }

    process->entry_point = entry_point;
    process->state = PROCESS_READY;
    process->type = PROCESS_KERNEL;
    process->pid = next_pid++;
    process->user_pages = NULL;

    process->kernel_stack = KERNEL_STACK_BASE + (process->pid - 1) * KERNEL_STACK_SLOT;

    process->kernel_stack_top = process->kernel_stack + PAGE_SIZE;

    unsigned int stack_physical = pmm_alloc_page();
    process->kernel_stack_physical = stack_physical;
    if(!stack_physical) {
        address_space_destroy(&process->address_space);
        kfree(process);
        return NULL;
    }
    unsigned int user_stack_physical = pmm_alloc_page();
    if (!user_stack_physical) {
        address_space_destroy(&process->address_space);
        pmm_free_page(process->kernel_stack_physical);
        kfree(process);
        return NULL;
    }

    process->user_stack_physical = user_stack_physical;
    if(address_space_map_page(&process->address_space,
                            USER_STACK_BASE,
                            user_stack_physical,
                            PAGE_WRITABLE | PAGE_USER) != 0) {
        pmm_free_page(user_stack_physical);
        pmm_free_page(process->kernel_stack_physical);
        address_space_destroy(&process->address_space);
        kfree(process);
        return NULL;

    }

    void* stack = paging_map_temporary(stack_physical);
    if(!stack) {
        pmm_free_page(stack_physical);
        address_space_destroy(&process->address_space);
        pmm_free_page(process->user_stack_physical);
        
        kfree(process);
        return NULL;
    }

    memset(stack, 0, PAGE_SIZE);
    paging_unmap_temporary();

    if (address_space_map_page(
            &process->address_space,
            process->kernel_stack,
            stack_physical,
            PAGE_WRITABLE
        ) != 0) {
        pmm_free_page(stack_physical);
        pmm_free_page(process->user_stack_physical);
        
        address_space_destroy(&process->address_space);
        kfree(process);
        return NULL;
    }

    if(address_space_map_page(&process->address_space, 0xB8000, 0xB8000, PAGE_WRITABLE | PAGE_USER) != 0)  {
        pmm_free_page(stack_physical);
        address_space_destroy(&process->address_space);
        pmm_free_page(process->user_stack_physical);
        
        kfree(process);
        return NULL;
    }

    stack = paging_map_temporary(stack_physical);
    if(!stack) {
        pmm_free_page(stack_physical);
        pmm_free_page(process->user_stack_physical);
        
        address_space_destroy(&process->address_space);
        kfree(process);
        return NULL;
    }

    unsigned int* stack_frame = (unsigned int*)((unsigned int)stack +  PAGE_SIZE - 52);
    for(unsigned int i = 0; i < 8; i++) {
        stack_frame[i] = 0;
    }
    stack_frame[8] = (unsigned int)process_start;
    stack_frame[9] = entry_point;
    process->saved_kernel_esp = process->kernel_stack + PAGE_SIZE - 52;

    paging_unmap_temporary();
    return process;
}

process_t* process_create_idle(void) {
    process_t* process = process_create((unsigned int)idle_main);

    if (!process) {
        return NULL;
    }

    process->type = PROCESS_KERNEL;
    return process;
}

static unsigned int boot_saved_esp;
void process_switch_to(process_t* process) {
    if(!process) {
        return;
    }

    unsigned int* old_esp;
    if(current_process) {
        old_esp = &current_process->saved_kernel_esp;
        if (current_process->state == PROCESS_RUNNING) {
            current_process->state = PROCESS_READY;
        }
    }
    else {
        old_esp = &boot_saved_esp;
    }

    process->state = PROCESS_RUNNING;
    current_process = process;

    tss_set_kernel_stack(process->kernel_stack_top);
    context_switch(
        old_esp,
        process->saved_kernel_esp,
        process->address_space.page_directory_physical
    );
    
}

void process_exit(void) {
    if(!current_process) {
        return;
    }
    process_t* terminated = current_process;
    terminated->state = PROCESS_TERMINATED;
    if (terminated->module_handle) {
        module_release(&terminated->module_handle);
    }

    scheduler_remove(terminated);
    scheduler_defer_destroy(terminated);

    process_t* next = scheduler_next();

    if(next) {
        process_switch_to(next);
    }
    
    while(1) {
        __asm__ volatile("cli; hlt");
    }
}


process_t* process_create_user(const unsigned char* program, unsigned int size) {
    if (!program || size == 0) {
        return NULL;
    }

    process_t* process = process_create(0);
    if (!process) {
        return NULL;
    }

    if (!elf_load_image(process, program, size)) {
        process_free_user_pages(process);
        address_space_destroy(&process->address_space);
        pmm_free_page(process->kernel_stack_physical);
        pmm_free_page(process->user_stack_physical);
        kfree(process);
        return NULL;
    }

    void* stack = paging_map_temporary(process->kernel_stack_physical);
    if (!stack) {
        process_free_user_pages(process);
        address_space_destroy(&process->address_space);
        pmm_free_page(process->kernel_stack_physical);
        pmm_free_page(process->user_stack_physical);
        kfree(process);
        return NULL;
    }

    unsigned int* stack_frame =
        (unsigned int*)((unsigned int)stack + PAGE_SIZE - 52);

    stack_frame[8] = (unsigned int)process_start_user;
    stack_frame[9] = process->entry_point;

    paging_unmap_temporary();

    process->type = PROCESS_USER;
    scheduler_add(process);

    return process;
}

int process_allocate_user_page(process_t* process, unsigned int virtual_address, unsigned int flags) {
    if (!process) {
        return 0;
    }

    virtual_address &= ~(PAGE_SIZE - 1);
    unsigned int existing_page =
        process_get_user_page(process, virtual_address);

    if (existing_page) {
        return address_space_update_page_flags(
            &process->address_space,virtual_address,flags | PAGE_USER
        ) == 0;
    }

    process_page_t* page = kmalloc(sizeof(process_page_t));

    if (!page) {
        return 0;
    }

    unsigned int physical_address = pmm_alloc_page();

    if (!physical_address) {
        kfree(page);
        return 0;
    }

    if (address_space_map_page(
            &process->address_space,
            virtual_address,
            physical_address,
            flags | PAGE_USER) != 0) {
        pmm_free_page(physical_address);
        kfree(page);
        return 0;
    }

    void* mapping = paging_map_temporary(physical_address);

    if (!mapping) {
        address_space_unmap_page(&process->address_space, virtual_address);
        pmm_free_page(physical_address);
        kfree(page);
        return 0;
    }

    memset(mapping, 0, PAGE_SIZE);
    paging_unmap_temporary();

    page->virtual_address = virtual_address;
    page->physical_address = physical_address;
    page->next = process->user_pages;

    process->user_pages = page;

    return 1;
}

unsigned int process_get_user_page(process_t* process, unsigned int virtual_address) {
    virtual_address &= ~(PAGE_SIZE - 1);

    process_page_t* page = process->user_pages;

    while (page) {
        if (page->virtual_address == virtual_address) {
            return page->physical_address;
        }

        page = page->next;
    }

    return 0;
}

int process_copy_to_user(process_t* process, unsigned int destination, const void* source, unsigned int size) {
    if (!process || !source || size == 0) {
        return 0;
    }

    const unsigned char* src = source;

    while (size > 0) {
        unsigned int page_address = destination & ~(PAGE_SIZE - 1);

        unsigned int physical_address = process_get_user_page(process, page_address);

        if (!physical_address) {
            return 0;
        }

        unsigned int offset = destination - page_address;
        unsigned int chunk = PAGE_SIZE - offset;

        if (chunk > size) {
            chunk = size;
        }

        void* mapping = paging_map_temporary(physical_address);

        if (!mapping) {
            return 0;
        }

        memcpy((unsigned char*)mapping + offset, src,chunk);

        paging_unmap_temporary();

        destination += chunk;
        src += chunk;
        size -= chunk;
    }

    return 1;
}

int process_zero_user(process_t* process, unsigned int destination, unsigned int size) {
    if (!process) {
        return 0;
    }

    while (size > 0) {
        unsigned int page_address = destination & ~(PAGE_SIZE - 1);

        unsigned int physical_address = process_get_user_page(process, page_address);

        if (!physical_address) {
            return 0;
        }

        unsigned int offset = destination - page_address;
        unsigned int chunk = PAGE_SIZE - offset;

        if (chunk > size) {
            chunk = size;
        }

        void* mapping = paging_map_temporary(physical_address);

        if (!mapping) {
            return 0;
        }

        memset((unsigned char*)mapping + offset, 0, chunk);

        paging_unmap_temporary();

        destination += chunk;
        size -= chunk;
    }

    return 1;
}

void process_free_user_pages(process_t* process) {
    if (!process) {
        return;
    }

    process_page_t* page = process->user_pages;

    while (page) {
        process_page_t* next = page->next;
        
        pmm_free_page(page->physical_address);
        kfree(page);

        page = next;
    }

    process->user_pages = NULL;
}

int process_copy_from_user(process_t* process, void* destination, unsigned int source, unsigned int size) {
    if (!process || !destination) {
        return 0;
    }

    if (source >= 0xC0000000 || size > 0xC0000000 - source) {
        return 0;
    }

    unsigned char* dst = destination;

    while (size > 0) {
        unsigned int page_address = source & ~(PAGE_SIZE - 1);
        unsigned int physical_address = process_get_user_page(process, page_address);

        if (!physical_address) {
            return 0;
        }

        unsigned int offset = source - page_address;
        unsigned int chunk = PAGE_SIZE - offset;

        if (chunk > size) {
            chunk = size;
        }

        void* mapping = paging_map_temporary(physical_address);

        if (!mapping) {
            return 0;
        }

        memcpy(dst, (unsigned char*)mapping + offset, chunk);

        paging_unmap_temporary();

        source += chunk;
        dst += chunk;
        size -= chunk;
    }

    return 1;
}