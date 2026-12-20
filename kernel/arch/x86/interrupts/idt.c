#include "idt.h"
#include "../../../drivers/keyboard/keyboard.h"
#include "print.h"
#include "kernel/console.h"
#include "memory/vmm.h"
#include "kernel/syscall/syscall.h"
#include "kernel/process/process.h"

extern void divide_error_stub(void);
extern void invalid_opcode_stub(void);
extern void general_protection_stub(void);
extern void page_fault_stub(void);
extern void syscall_stub(void);

enum {
    EXCEPTION_DIVIDE_ERROR = 0,
    EXCEPTION_INVALID_OPCODE = 6,
    EXCEPTION_GENERAL_PROTECTION = 13,
    EXCEPTION_PAGE_FAULT = 14,
};

typedef struct {
    unsigned int vector;
    unsigned int error_code;
    unsigned int eip;
    unsigned int cs;
} exception_frame_t;

static const struct {
    const char* name;
    int exit_status;
} exceptions[] = {
    [EXCEPTION_DIVIDE_ERROR] = {"#DE divide error", PROCESS_STATUS_DIVIDE_ERROR},
    [EXCEPTION_INVALID_OPCODE] = {"#UD invalid opcode", PROCESS_STATUS_INVALID_OPCODE},
    [EXCEPTION_GENERAL_PROTECTION] = {"#GP general protection", PROCESS_STATUS_GENERAL_PROTECTION},
    [EXCEPTION_PAGE_FAULT] = {"#PF page fault", PROCESS_STATUS_PAGE_FAULT},
};

struct IDT_ENTRY {
    unsigned short int offset_lowerbits;
    unsigned short int section_selector;
    unsigned char zero;
    unsigned char type_attr;
    unsigned short int offset_higherbits;
};

#define KEYBOARD_BUFFER_SIZE    128
static volatile char keyboard_buffer[KEYBOARD_BUFFER_SIZE];
static volatile unsigned int keyboard_head = 0;
static volatile unsigned int keyboard_tail = 0;

void keyboard_buffer_push(char c) {
    unsigned int next =
        (keyboard_head + 1) % KEYBOARD_BUFFER_SIZE;

    if (next != keyboard_tail) {
        keyboard_buffer[keyboard_head] = c;
        keyboard_head = next;
    }
}

int keyboard_buffer_pop(void) {
    if (keyboard_tail == keyboard_head) {
        return -1;
    }

    char c = keyboard_buffer[keyboard_tail];
    keyboard_tail =
        (keyboard_tail + 1) % KEYBOARD_BUFFER_SIZE;

    return (unsigned char)c;
}

unsigned char keyboard_map[128] =
{
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8',	/* 9 */
   '9', '0', '-', '=', '\b',	/* Backspace */
   '\t',			/* Tab */
   'q', 'w', 'e', 'r',	/* 19 */
   't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',	/* Enter key */
    0,			/* 29   - Control */
   'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';',	/* 39 */
   '\'', '`',   0,		/* Left shift */
   '\\', 'z', 'x', 'c', 'v', 'b', 'n',			/* 49 */
   'm', ',', '.', '/',   0,				/* Right shift */
   '*',
    0,	/* Alt */
   ' ',	/* Space bar */
    0,	/* Caps lock */
    0,	/* 59 - F1 key ... > */
    0,   0,   0,   0,   0,   0,   0,   0,
    0,	/* < ... F10 */
    0,	/* 69 - Num lock*/
    0,	/* Scroll Lock */
    0,	/* Home key */
    0,	/* Up Arrow */
    0,	/* Page Up */
   '-',
    0,	/* Left Arrow */
    0,
    0,	/* Right Arrow */
   '+',
    0,	/* 79 - End key*/
    0,	/* Down Arrow */
    0,	/* Page Down */
    0,	/* Insert Key */
    0,	/* Delete Key */
    0,   0,   0,
    0,	/* F11 Key */
    0,	/* F12 Key */
     0,	/* All other keys are undefined */
};

unsigned char shift_keyboard_map[128] = {
    0,  27, '!', '@', '#', '$', '%', '^', '&', '*', /* 9 */
   '(', ')', '_', '+', '\b',    /* Backspace */
   '\t',            /* Tab */
   'Q', 'W', 'E', 'R',  /* 19 */
   'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',    /* Enter key */
    0,          /* 29   - Control */
   'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':',    /* 39 */
   '\"', '~',   0,      /* Left shift */
   '|', 'Z', 'X', 'C', 'V', 'B', 'N',          /* 49 */
   'M', '<', '>', '?',   0,             /* Right shift */
   '*',
    0,  /* Alt */
   ' ', /* Space bar */
    0,  /* Caps lock */
    0,  /* F1 ... */
    0,   0,   0,   0,   0,   0,   0,   0,
    0,  /* F10 */
    0,  /* Num lock */
    0,  /* Scroll Lock */
    0,  /* Home */
    0,  /* Up */
    0,  /* Page Up */
   '_',
    0,  /* Left */
    0,
    0,  /* Right */
   '+',
    0,  /* End */
    0,  /* Down */
    0,  /* Page Down */
    0,  /* Insert */
    0,  /* Delete */
    0,   0,   0,
    0,  /* F11 */
    0,  /* F12 */
    0,
};

struct IDT_ENTRY IDT[IDT_SIZE];


void idt_init(void) {

    // Keyboad init
    unsigned long keyboard_address;
    unsigned long idt_address;
    unsigned long idt_ptr[2];

    keyboard_address = (unsigned long) keyboard_handler;
    IDT[0x21].offset_lowerbits = keyboard_address & 0xFFFF;
    IDT[0x21].section_selector = 0x08;
    IDT[0x21].zero             = 0;
    IDT[0x21].type_attr        = 0x8e;
    IDT[0x21].offset_higherbits= (keyboard_address & 0xFFFF0000) >> 16;


    write_port(0x20 , 0x11);
    write_port(0xA0 , 0x11);

    write_port(0x21 , 0x20);
    write_port(0xA1 , 0x28);

    write_port(0x21 , 0x00);  
    write_port(0xA1 , 0x00);  

    write_port(0x21 , 0x01);
    write_port(0xA1 , 0x01);

    write_port(0x21 , 0xff);
    write_port(0xA1 , 0xff);

    idt_address = (unsigned long)IDT ;
    idt_ptr[0] = (sizeof(IDT) - 1) | ((idt_address & 0xFFFF) << 16);
    idt_ptr[1] = idt_address >> 16;

    idt_set_entry(EXCEPTION_DIVIDE_ERROR, (unsigned long)divide_error_stub, 0x08, 0x8E);
    idt_set_entry(EXCEPTION_INVALID_OPCODE, (unsigned long)invalid_opcode_stub, 0x08, 0x8E);
    idt_set_entry(EXCEPTION_GENERAL_PROTECTION, (unsigned long)general_protection_stub, 0x08, 0x8E);
    idt_set_entry(EXCEPTION_PAGE_FAULT, (unsigned long)page_fault_stub, 0x08, 0x8E);
    idt_set_entry(0x80, (unsigned long)syscall_stub, 0x08, 0xEE);


    load_idt(idt_ptr);
    kprintf("IDT init\n");
}

void kb_init(void) {
    unsigned char mask = read_port(0x21);
    mask &= ~(1 << 1); 
    mask &= ~(1 << 2); 
    write_port(0x21, mask); 
    kprintf("Keyboard init\n");
}

static int extended_code = 0;
static int shift_pressed = 0;

void keyboard_handler_main(void) {
    unsigned char status;
    unsigned char scancode;

    status = read_port(KEYBOARD_STATUS_PORT);
    
    if (status & 0x01) {
        scancode = read_port(KEYBOARD_DATA_PORT);

        // Shift button pressed
        if(scancode == 0x2A || scancode == 0x36) {
            shift_pressed = 1;
            write_port(0x20, 0x20);
            return;
        }

        // Shift button release
        if (scancode == 0xAA || scancode == 0xB6) {
            shift_pressed = 0;
            write_port(0x20, 0x20);
            return;
        }

        if (scancode == 0xE0) {
            extended_code = 1;
            write_port(0x20, 0x20);
            return;
        }

        if (scancode & 0x80) {
            extended_code = 0; 
            write_port(0x20, 0x20);
            return;
        }

        if (extended_code && console_is_vga()) {
            switch (scancode) {
                case 0x49: // Page Up
                    vga_scroll_page(1);
                    break;
                case 0x51: // Page Down
                    vga_scroll_page(0);
                    break;
                case 0x4B:
                    vga_move_cursor(-1);
                    break;
                case 0x4D:
                    vga_move_cursor(1);
                    break;
            }
            extended_code = 0;
        } 
        else if (!extended_code) {
            char ascii = shift_pressed ? shift_keyboard_map[scancode]  : keyboard_map[scancode];
            if (ascii != 0) {
                if (console_is_vga()) {
                    vga_follow_output();
                }
                keyboard_buffer_push(ascii);
                syscall_wake_reader();
                write_port(0x20, 0x20);
                return;
            }
        }
        extended_code = 0;
    }
    write_port(0x20, 0x20);
}

void exception_handler(const exception_frame_t* frame) {
    const int user_mode = (frame->cs & 3U) == 3U;
    unsigned int fault_address = 0;
    if (frame->vector == EXCEPTION_PAGE_FAULT) {
        __asm__ volatile("mov %%cr2, %0" : "=r"(fault_address));
        if (!user_mode && vmm_handle_page_fault(fault_address, frame->error_code) == 0) {
            return;
        }
    }

    const char* name = exceptions[frame->vector].name;
    const int exit_user = user_mode && current_process && current_process->type == PROCESS_USER;
    if (exit_user) {
        kprintf("User exception %s in PID %u\n", name, current_process->pid);
    } else {
        kprintf("Kernel exception %s\n", name);
    }
    kprintf("EIP=%u CS=%u error=%u\n", frame->eip, frame->cs, frame->error_code);
    if (frame->vector == EXCEPTION_PAGE_FAULT) {
        kprintf("Fault address=%u\n", fault_address);
    }

    if (exit_user) {
        process_exit(exceptions[frame->vector].exit_status);
    }

    kprintf("Kernel halted\n");
    for (;;) {
        __asm__ volatile("cli; hlt");
    }
}

void idt_set_entry(unsigned char num, unsigned long base, unsigned short sel, unsigned char flags) {
    IDT[num].offset_lowerbits  = base & 0xFFFF;
    IDT[num].section_selector  = sel;
    IDT[num].zero              = 0;
    IDT[num].type_attr         = flags;
    IDT[num].offset_higherbits = (base & 0xFFFF0000) >> 16;
}

void sti() {
    __asm__ volatile("sti");
}
