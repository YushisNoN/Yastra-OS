#pragma once

#define KEYBOARD_DATA_PORT 0x60
#define KEYBOARD_STATUS_PORT 0x64
#define IDT_SIZE 256
extern void keyboard_handler(void);
extern char read_port(unsigned short port);
extern void write_port(unsigned short port, unsigned char data);
extern void load_idt(unsigned long *idt_ptr);


extern unsigned char keyboard_map[128];
extern unsigned char shift_keyboard_map[128];
void keyboard_buffer_push(char c);
int keyboard_buffer_pop(void);