
#include "kernel/core/symbols.h"

static kernel_symbol_t symbols[KERNEL_SYMBOL_MAX];
static unsigned int symbol_count = 0;

static int string_equals(const char* a, const char* b) {
    if (!a || !b)
        return 0;

    while (*a && *b) {
        if (*a != *b)
            return 0;

        a++;
        b++;
    }

    return *a == *b;
}

void symbols_init(void) {
    symbol_count = 0;
}

int symbol_register(const char* name, unsigned int address) {
    if (!name || !address || symbol_count >= KERNEL_SYMBOL_MAX)
        return -1;

    if (symbol_find(name))
        return -1;

    symbols[symbol_count].name = name;
    symbols[symbol_count].address = address;
    symbol_count++;

    return 0;
}

unsigned int symbol_find(const char* name) {
    if (!name)
        return 0;

    for (unsigned int i = 0; i < symbol_count; i++) {
        if (string_equals(symbols[i].name, name))
            return symbols[i].address;
    }

    return 0;
}
