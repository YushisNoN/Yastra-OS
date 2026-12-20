#pragma once

#ifndef SYMBOLS_H
#define SYMBOLS_H

#define KERNEL_SYMBOL_MAX 128

typedef struct {
    const char* name;
    unsigned int address;
} kernel_symbol_t;

int symbol_register(const char* name, unsigned int address);
unsigned int symbol_find(const char* name);

void symbols_init(void);

#endif
