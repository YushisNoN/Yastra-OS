#include "../../include/kernel/print.h"
#include "kernel/console.h"
#include "uapi/syscall.h"
#include "../drivers/keyboard/keyboard.h"
#include <stdarg.h>

static const console_driver_t* serial_driver;
static int serial_active;

#define VGA_COLUMNS 80
#define VGA_ROWS 25
#define VGA_HISTORY_ROWS 128

static unsigned short vga_screen[VGA_ROWS][VGA_COLUMNS];
static unsigned short vga_history[VGA_HISTORY_ROWS][VGA_COLUMNS];
static unsigned int history_next;
static unsigned int history_count;
static unsigned int view_offset;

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
    if (output == CONSOLE_QUERY) {
        return serial_active ? CONSOLE_SERIAL : CONSOLE_VGA;
    }
    if (output == CONSOLE_VGA) {
        serial_active = 0;
        vga_follow_output();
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

static void render_vga(void) {
    unsigned int oldest = (history_next + VGA_HISTORY_ROWS - history_count) % VGA_HISTORY_ROWS;
    for (unsigned int row = 0; row < VGA_ROWS; row++) {
        unsigned int line = history_count - view_offset + row;
        const unsigned short* cells = line < history_count
            ? vga_history[(oldest + line) % VGA_HISTORY_ROWS]
            : vga_screen[line - history_count];
        for (unsigned int col = 0; col < VGA_COLUMNS; col++) {
            video_memory[row * VGA_COLUMNS + col] = cells[col];
        }
    }

    outb(0x3D4, 0x0A);
    unsigned char start = read_port(0x3D5);
    outb(0x3D5, view_offset ? start | 0x20 : start & ~0x20U);
    if (!view_offset) {
        update_cursor(cursor_offset);
    }
}

void vga_scroll_page(int older) {
    const unsigned int page = VGA_ROWS - 1;
    if (older) {
        view_offset += page;
        if (view_offset > history_count) {
            view_offset = history_count;
        }
    } else {
        view_offset = view_offset > page ? view_offset - page : 0;
    }
    render_vga();
}

void vga_follow_output(void) {
    if (view_offset) {
        view_offset = 0;
        render_vga();
    }
}

void vga_move_cursor(int delta) {
    int next = cursor_offset + delta;
    if (!view_offset && next >= 0 && next < VGA_ROWS * VGA_COLUMNS) {
        cursor_offset = next;
        update_cursor(cursor_offset);
    }
}

static void scroll_screen(void) {
    for (unsigned int col = 0; col < VGA_COLUMNS; col++) {
        vga_history[history_next][col] = vga_screen[0][col];
    }
    history_next = (history_next + 1) % VGA_HISTORY_ROWS;
    if (history_count < VGA_HISTORY_ROWS) {
        history_count++;
    }
    for (unsigned int row = 0; row < VGA_ROWS - 1; row++) {
        for (unsigned int col = 0; col < VGA_COLUMNS; col++) {
            vga_screen[row][col] = vga_screen[row + 1][col];
        }
    }
    for (unsigned int col = 0; col < VGA_COLUMNS; col++) {
        vga_screen[VGA_ROWS - 1][col] = 0x0F20;
    }
    if (view_offset && view_offset < history_count) {
        view_offset++;
    }
    cursor_offset = (VGA_ROWS - 1) * VGA_COLUMNS;
    render_vga();
}

static void write_vga_cell(unsigned short cell) {
    vga_screen[cursor_offset / VGA_COLUMNS][cursor_offset % VGA_COLUMNS] = cell;
    if (!view_offset) {
        video_memory[cursor_offset] = cell;
    }
}

static void vga_write_char(char symbol) {
    if(symbol == '\n') {
        cursor_offset = (cursor_offset / VGA_COLUMNS + 1) * VGA_COLUMNS;
    }
    else if(symbol == '\b') {
        if(cursor_offset > 0) {
            cursor_offset--;
            write_vga_cell(0x0F20);
        }
    } 
    else {
        write_vga_cell(0x0F00 | (unsigned char)symbol);
        cursor_offset++;
    }
    if(cursor_offset >= VGA_ROWS * VGA_COLUMNS) {
        scroll_screen();
    } else if (!view_offset) {
        update_cursor(cursor_offset);
    }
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
    for (unsigned int row = 0; row < VGA_ROWS; row++) {
        for (unsigned int col = 0; col < VGA_COLUMNS; col++) {
            vga_screen[row][col] = 0x0720;
        }
    }
    cursor_offset = 0;
    view_offset = 0;
    render_vga();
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
