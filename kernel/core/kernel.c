#include <stdarg.h>
#include "idt.h"
#include "print.h"
#include "shell.h"
#include "pit.h"
#include "e820.h"
#include "memory/pmm.h"
#include "memory/heap.h"
#include "memory/paging.h"
#include "memory/vmm.h"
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

int cursor_offset = 0;
unsigned short* video_memory = (unsigned short*) 0xB8000;
struct boot_info boot_info; 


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
        module_import_demo();
    }

    idt_init();
    if(vmm_add_region(0x40000000,0x40010000,VMA_READ | VMA_WRITE) != 0) {
        kprintf("VMA registration FAILED!\n");
    }

    pit_init(100);
    kb_init();

    scheduler_init();
    process_t* idle = process_create_idle();
    scheduler_set_idle(idle);

    process_t* user_process = process_create_user(_binary_user_elf_start,
        (unsigned int)(_binary_user_elf_end - _binary_user_elf_start));
    process_switch_to(user_process);

    while(1) {
        __asm__("hlt");
    }
}
