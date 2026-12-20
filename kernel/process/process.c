#include "kernel/process/process.h"
#include "kernel/process/scheduler.h"
#include "kernel/process/context.h"
#include "kernel/loader/elf.h"
#include "kernel/gdt/tss.h"
#include "memory/pmm.h"
#include "memory/paging.h"
#include "memory/heap.h"
#include "memory/vmm.h"
#include "string.h"


extern void process_start(void);
extern void process_start_user(void);

process_t *current_process = NULL;
static process_t* terminated_processes;
static process_t* process_list;
static unsigned char kernel_stack_slots[KERNEL_STACK_LIMIT];
static unsigned int next_pid = 1;

static void publish_process(process_t* process, const char* path) {
    const char* name = path;
    for (const char* ch = path; *ch; ch++) {
        if (*ch == '/') {
            name = ch + 1;
        }
    }
    for (unsigned int i = 0; i < sizeof(process->name) - 1 && name[i]; i++) {
        process->name[i] = name[i] >= ' ' && name[i] <= '~' ? name[i] : '?';
    }
    process->all_next = process_list;
    process_list = process;
}

static void forget_process(process_t* process) {
    process_t** link = &process_list;
    while (*link != process) {
        link = &(*link)->all_next;
    }
    *link = process->all_next;
    kfree(process);
}

int process_get_info(unsigned int after_pid, process_info_t* info) {
    process_t* next = NULL;
    for (process_t* process = process_list; process; process = process->all_next) {
        if (process->pid > after_pid) {
            next = process;
        } else {
            // The list is in descending PID order.
            break;
        }
    }
    if (!next) {
        return 0;
    }

    *info = (process_info_t){
        .pid = next->pid,
        .parent_pid = next->parent ? next->parent->pid : 0,
        .state = next->state,
        .cpu_ticks = next->cpu_ticks,
        .rr_dispatches = next->rr_dispatches,
        .yastra_dispatches = next->yastra_dispatches,
    };
    memcpy(info->name, next->name, sizeof(info->name));
    return 1;
}

static void idle_main(void) {
    while(1) {
        __asm__ volatile("sti; hlt");
    }
}

static int allocate_kernel_stack(process_t* process) {
    unsigned int slot = 0;
    while (slot < KERNEL_STACK_LIMIT && kernel_stack_slots[slot]) {
        slot++;
    }
    if (slot == KERNEL_STACK_LIMIT) {
        return 0;
    }

    unsigned int physical = pmm_alloc_page();
    if (!physical) {
        return 0;
    }

    // The bootstrap page table for this range is shared by every process.
    unsigned int address = KERNEL_STACK_BASE + slot * KERNEL_STACK_SLOT;
    if (paging_map_page(address, physical, PAGE_WRITABLE) != 0) {
        pmm_free_page(physical);
        return 0;
    }

    kernel_stack_slots[slot] = 1;
    process->kernel_stack = address;
    process->kernel_stack_physical = physical;
    process->kernel_stack_top = address + PAGE_SIZE;
    memset((void*)address, 0, PAGE_SIZE);
    return 1;
}

static void release_process_memory(process_t* process) {
    if (process->address_space.page_directory_physical) {
        address_space_destroy(&process->address_space);
    }
    process_free_user_pages(process);

    if (process->kernel_stack) {
        unsigned int slot = (process->kernel_stack - KERNEL_STACK_BASE) / KERNEL_STACK_SLOT;
        paging_unmap_page(process->kernel_stack);
        pmm_free_page(process->kernel_stack_physical);
        kernel_stack_slots[slot] = 0;
        process->kernel_stack = 0;
    }
}

process_t* process_create(unsigned int entry_point) {
    if (next_pid > 0x7FFFFFFFU) {
        return NULL;
    }

    process_t* process = kmalloc(sizeof(process_t));
    if (!process) {
        return NULL;
    }
    memset(process, 0, sizeof(*process));

    // The boot GDT still lives in the stage-2 page and needs a supervisor mapping.
    if (address_space_create(&process->address_space) != 0 ||
        address_space_map_page(&process->address_space, 0x8000, 0x8000, PAGE_WRITABLE) != 0 ||
        !allocate_kernel_stack(process)) {
        release_process_memory(process);
        kfree(process);
        return NULL;
    }

    process->entry_point = entry_point;
    process->state = PROCESS_READY;
    process->type = PROCESS_KERNEL;
    process->pid = next_pid++;

    process->saved_kernel_esp = process->kernel_stack_top - 52;
    unsigned int* stack_frame = (unsigned int*)process->saved_kernel_esp;
    stack_frame[8] = (unsigned int)process_start;
    stack_frame[9] = entry_point;
    return process;
}

process_t* process_create_idle(void) {
    process_t* process = process_create((unsigned int)idle_main);

    if (!process) {
        return NULL;
    }

    process->type = PROCESS_KERNEL;
    publish_process(process, "idle");
    return process;
}

static unsigned int boot_saved_esp;
void process_switch_to(process_t* process) {
    if(!process) {
        return;
    }

    scheduler_note_switch(current_process, process);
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

void process_reap_terminated(void) {
    while (terminated_processes) {
        process_t* dead = terminated_processes;
        terminated_processes = dead->next;
        dead->next = NULL;
        release_process_memory(dead);
        if (!dead->parent) {
            forget_process(dead);
        }
    }
}

void process_exit(int status) {
    process_t* terminated = current_process;
    if (!terminated) {
        return;
    }

    while (terminated->children) {
        process_t* child = terminated->children;
        terminated->children = child->sibling;
        child->parent = NULL;
        child->sibling = NULL;
        if (child->state == PROCESS_TERMINATED && !child->kernel_stack) {
            forget_process(child);
        }
    }
    for (unsigned int i = 0; i < PROCESS_FILE_LIMIT; i++) {
        if (terminated->files[i].node) {
            terminated->files[i].node->open_count--;
            terminated->files[i] = (process_file_t){0};
        }
    }

    terminated->exit_status = status;
    terminated->state = PROCESS_TERMINATED;
    if (terminated->parent && terminated->parent->waiting_pid == terminated->pid) {
        scheduler_unblock(terminated->parent);
    }

    scheduler_remove(terminated);
    terminated->next = terminated_processes;
    terminated_processes = terminated;
    process_switch_to(scheduler_next());

    while (1) {
        __asm__ volatile("cli; hlt");
    }
}

process_t* process_create_user(const unsigned char* program, unsigned int size, const char* name) {
    if (!program || size == 0) {
        return NULL;
    }

    process_t* process = process_create(0);
    if (!process) {
        return NULL;
    }

    if (!process_allocate_user_page(process, USER_STACK_BASE, PAGE_WRITABLE) ||
        !elf_load_image(process, program, size)) {
        release_process_memory(process);
        kfree(process);
        return NULL;
    }

    unsigned int* stack_frame = (unsigned int*)process->saved_kernel_esp;
    stack_frame[8] = (unsigned int)process_start_user;
    stack_frame[9] = process->entry_point;
    process->type = PROCESS_USER;
    publish_process(process, name);
    scheduler_add(process);
    return process;
}

int process_spawn(const unsigned char* program, unsigned int size, const char* name) {
    if (!current_process || current_process->type != PROCESS_USER) {
        return -1;
    }

    process_t* child = process_create_user(program, size, name);
    if (!child) {
        return -1;
    }

    child->parent = current_process;
    child->sibling = current_process->children;
    current_process->children = child;
    return (int)child->pid;
}

int process_wait(unsigned int pid, int* status) {
    if (!current_process || !pid) {
        return -1;
    }

    process_t* parent = current_process;
    process_t* child = parent->children;
    while (child && child->pid != pid) {
        child = child->sibling;
    }
    if (!child) {
        return -1;
    }

    // The syscall gate has interrupts disabled while publishing the waiter.
    parent->waiting_pid = pid;
    while (child->state != PROCESS_TERMINATED) {
        scheduler_block_current();
    }
    parent->waiting_pid = 0;

    // The child may have exited just before returning here via a switch.
    process_reap_terminated();
    if (status) {
        *status = child->exit_status;
    }
    // Other children cannot change this list while the parent is waiting.
    process_t** link = &parent->children;
    while (*link != child) {
        link = &(*link)->sibling;
    }
    *link = child->sibling;
    forget_process(child);
    return (int)pid;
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
