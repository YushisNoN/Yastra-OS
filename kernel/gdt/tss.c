#include "kernel/gdt/tss.h"

typedef struct {
    unsigned int prev_tss;

    unsigned int esp0;
    unsigned int ss0;
    unsigned int esp1;

    unsigned int ss1;

    unsigned int esp2;
    unsigned int ss2;

    unsigned int cr3;
    unsigned int eip;
    unsigned int eflags;

    unsigned int eax;
    unsigned int ecx;
    unsigned int edx;
    unsigned int ebx;

    unsigned int esp;
    unsigned int ebp;
    unsigned int esi;
    unsigned int edi;

    unsigned int es;
    unsigned int cs;
    unsigned int ss;
    unsigned int ds;
    unsigned int fs;
    unsigned int gs;

    unsigned int ldt;

    unsigned short trap;
    unsigned short iomap_base;
} __attribute__((packed)) tss_t;

static tss_t tss;

typedef struct {
    unsigned short limit;
    unsigned int base;
} __attribute__((packed)) gdt_register_t;

void tss_set_kernel_stack(unsigned int stack) {
    tss.esp0 = stack;
}

void tss_init(void) {
    tss.ss0 = 0x10;
    tss.iomap_base = sizeof(tss);
    
    unsigned int base = (unsigned int)&tss;
    unsigned int limit = sizeof(tss) - 1;
    
    gdt_register_t gdtr;
    
    __asm__ volatile("sgdt %0" : "=m"(gdtr));
    unsigned long long* gdt_tss = (unsigned long long*)(gdtr.base + 0x28);

    *gdt_tss =
        ((unsigned long long)(limit & 0xFFFF)) |
        ((unsigned long long)(base & 0xFFFFFF) << 16) |
        ((unsigned long long)0x89 << 40) |
        ((unsigned long long)((limit >> 16) & 0xF) << 48) |
        ((unsigned long long)((base >> 24) & 0xFF) << 56);
    
    unsigned short selector = 0x28;
    __asm__ volatile("ltr %0" :: "r"(selector));
}