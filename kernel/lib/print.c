#include "../../include/kernel/print.h"
#include "kernel/console.h"
#include "uapi/syscall.h"
#include "../drivers/keyboard/keyboard.h"
#include <stdarg.h>

static const console_driver_t* serial_driver;
static int serial_active;

static unsigned int irq_save(void) {
    unsigned int flags;
    __asm__ volatile("pushfl; popl %0; cli" : "=r"(flags) :: "memory");
    return flags;
}

static void irq_restore(unsigned int flags) {
    if (flags & (1U << 9)) {
        __asm__ volatile("sti" ::: "memory");
    }
}

int console_register_serial(const console_driver_t* driver) {
    if (serial_driver || !driver || driver->abi_version != CONSOLE_ABI_VERSION ||
        !driver->write_char || !driver->clear || !driver->read_char) {
        return MODULE_UNAVAILABLE;
    }
    serial_driver = driver;
    return MODULE_OK;
}

int console_unregister_serial(const console_driver_t* driver) {
    if (!driver || driver != serial_driver) {
        return MODULE_UNAVAILABLE;
    }
    if (serial_active) {
        return MODULE_BUSY;
    }
    serial_driver = 0;
    return MODULE_OK;
}

int console_select(unsigned int output) {
    if (output == CONSOLE_VGA) {
        serial_active = 0;
        return 0;
    }
    if (output == CONSOLE_SERIAL && serial_driver) {
        serial_active = 1;
        return 0;
    }
    return -1;
}

int console_is_vga(void) {
    return !serial_active;
}

int console_read_char(void) {
    // Only the PIT interrupt calls this. It cannot interleave with module syscalls.
    return serial_active ? serial_driver->read_char() : -1;
}

static inline void outb(unsigned short port, unsigned char val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

void update_cursor(int offset) {
    int position = offset;

    outb(0x3D4, 0x0F);
    outb(0x3D5, (unsigned char)(position & 0xFF));

    outb(0x3D4, 0x0E);
    outb(0x3D5, (unsigned char)((position >> 8) & 0xFF));
}


void enable_cursor(unsigned char cursor_start, unsigned char cursor_end) {
    outb(0x3D4, 0x0A);
    outb(0x3D5, (read_port(0x3D5) & 0xC0) | cursor_start);

    outb(0x3D4, 0x0B);
    outb(0x3D5, (read_port(0x3D5) & 0xE0) | cursor_end);
}

static void scroll_screen(void) {
    
    for(int i = 0; i < 24 * 80; ++i) {
        video_memory[i] = video_memory[i + 80];
    }
    for(int i = 24 * 80; i < 25*80; ++i) {
        video_memory[i] = (0x0F << 8) | ' ';
    }
    cursor_offset = 24 * 80;
}

static void vga_write_char(char symbol) {
    if(symbol == '\n') {
        cursor_offset = (cursor_offset / 80 + 1) * 80;
    }
    else if(symbol == '\b') {
        if(cursor_offset > 0) {
            cursor_offset--;
            video_memory[cursor_offset] = (0x0F << 8) | ' ';
        }
    } 
    else {
        video_memory[cursor_offset] = (0x0F << 8) | symbol;
        cursor_offset++;
    }
    if(cursor_offset >= 2000) {
        scroll_screen();
    }
    update_cursor(cursor_offset);
}

void putchar(const char symbol) {
    unsigned int flags = irq_save();
    if (serial_active) {
        serial_driver->write_char(symbol);
    } else {
        vga_write_char(symbol);
    }
    irq_restore(flags);
}

void print_int(int num) {
    if(num == 0) {
        return;
    }
    print_int(num / 10);
    putchar('0' + (num % 10));
}

void print_uint(unsigned int num) {
    if(num == 0) {
        return;
    }
    print_uint(num / 10);
    putchar('0' + (num % 10));
}

void video_print(const char* message) {
    int i = 0;
    while(message[i] != '\0') {
        putchar(message[i++]);
    }
}

void kprintf(char* format, ...) {
    va_list ap;
    va_start(ap, format);

    while(*format) {
        if(*format == '%') {
            format++;
            if(*format == 'd') {
                int num = va_arg(ap, int);
                if(num == 0) {
                    putchar('0');
                } else if(num < 0) {
                    putchar('-');
                    print_int(num * (-1));
                } else {
                    print_int(num);
                }  
            } else if(*format == 's') {
                char* str = va_arg(ap, char*);
                while(*str) {
                    putchar(*str);
                    str++;
                }
            } else if(*format == 'c') {
                char c = (char)va_arg(ap, int);
                putchar(c);
            } else if(*format == 'u') {
                unsigned int c = (unsigned int)va_arg(ap, unsigned int);
                if (c == 0) {
                    putchar('0');
                } else {
                    print_uint(c);
                }
            }
        } 
        else {
            putchar(*format);
        }
        format++;
    }
    va_end(ap);
}

static void vga_clear(void) {
	unsigned int i = 0;
	while (i < 2000) {
        video_memory[i++] = (0x07 << 8) | ' ';
	}
    cursor_offset = 0;
    update_cursor(cursor_offset);
}

void clear_screen(void) {
    unsigned int flags = irq_save();
    if (serial_active) {
        serial_driver->clear();
    } else {
        vga_clear();
    }
    irq_restore(flags);
}
