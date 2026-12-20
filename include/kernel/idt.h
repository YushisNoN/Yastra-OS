#pragma once


void idt_init(void);
void kb_init(void);
void keyboard_handler_main(void);
void idt_set_entry(unsigned char num, unsigned long base, unsigned short sel, unsigned char flags);
void sti();