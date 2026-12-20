#include <stdarg.h>
#include "idt.h"
#include "print.h"
#include "pit.h"
#include "e820.h"
#include "memory/pmm.h"
#include "memory/heap.h"
#include "memory/paging.h"
#include "kernel/process/process.h"
#include "kernel/process/scheduler.h"
#include "kernel/gdt/tss.h"
#include "kernel/fs/ramfs.h"
#include "kernel/module/module.h"

extern unsigned char __bss_start[];
extern unsigned char __bss_end[];
extern unsigned char _kernel_end[];

extern unsigned char _binary_user_elf_start[];
extern unsigned char _binary_user_elf_end[];
extern unsigned char _binary_demo_elf_start[];
extern unsigned char _binary_demo_elf_end[];
extern unsigned char _binary_worker_elf_start[];
extern unsigned char _binary_worker_elf_end[];

int cursor_offset = 0;
unsigned short* video_memory = (unsigned short*)0xC00B8000;
struct boot_info boot_info; 

static void install_user_program(vfs_node_t* directory, const char* name,
                                 const unsigned char* image, unsigned int size) {
    vfs_node_t* file = ramfs_create_file(directory, name);
    if (file && vfs_write(file, 0, image, size) == (int)size) {
        file->read_only = 1;
    } else {
        kprintf("Could not install /bin/%s\n", name);
    }
}

static void install_user_programs(void) {
    vfs_node_t* directory = ramfs_create_directory(ramfs_root(), "bin");
    if (!directory) {
        kprintf("Could not create /bin\n");
        return;
    }

    install_user_program(directory, "demo", _binary_demo_elf_start,
                         (unsigned int)(_binary_demo_elf_end - _binary_demo_elf_start));
    install_user_program(directory, "worker", _binary_worker_elf_start,
                         (unsigned int)(_binary_worker_elf_end - _binary_worker_elf_start));
}

void kernel_main(struct boot_info* info) {
    tss_init();
    clear_screen();
    enable_cursor(14, 15);
    kprintf("Hello from Kernel!\n");
    if(!pmm_init(info)) {
        kprintf("PMM initialization failed!\n");

        while(1) {
            __asm__("hlt");
        }
    }

    kprintf("PMM initialized!\n");
    paging_init();
    kprintf("TEMP PDE: %u\n",((unsigned int*)PAGE_DIRECTORY)[1022]);
    heap_init();
    if (ramfs_init() != 0) {
        kprintf("RAMFS initialization failed!\n");
    } else {
        install_user_programs();
        module_import_available();
    }

    idt_init();

    pit_init(100);
    kb_init();

    scheduler_init();
    process_t* idle = process_create_idle();
    if (!idle) {
        kprintf("Could not create idle process\n");
        while (1) {
            __asm__ volatile("hlt");
        }
    }
    scheduler_set_idle(idle);

    process_t* user_process = process_create_user(_binary_user_elf_start,
        (unsigned int)(_binary_user_elf_end - _binary_user_elf_start), "shell");
    process_switch_to(user_process);

    while(1) {
        __asm__("hlt");
    }
}
