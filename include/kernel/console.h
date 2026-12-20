#pragma once

#define CONSOLE_ABI_VERSION 1U

typedef struct {
    unsigned int abi_version;
    void (*write_char)(char value);
    void (*clear)(void);
    int (*read_char)(void);
} console_driver_t;

int console_register_serial(const console_driver_t* driver);
int console_unregister_serial(const console_driver_t* driver);
int console_select(unsigned int output);
int console_is_vga(void);
int console_read_char(void);
