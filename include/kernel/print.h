#pragma once

extern int cursor_offset;
extern unsigned short* video_memory;

void update_cursor(int offset);
void putchar(const char symbol);
void print_int(int num);
void video_print(const char* message);
void kprintf(char* format, ...);
void clear_screen(void);
void enable_cursor(unsigned char cursor_start, unsigned char cursor_end);
void vga_scroll_page(int older);
void vga_follow_output(void);
void vga_move_cursor(int delta);
