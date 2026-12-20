#include "string.h"

void* memset(void* ptr, int value, unsigned int size) {
    unsigned char* bytes = (unsigned char*)ptr;

    for(unsigned int i = 0; i < size; i++) {
        bytes[i] = (unsigned char)value;
    }

    return ptr;
}

void* memcpy(void* destination, const void* source, unsigned int size) {
    unsigned char* dest = destination;
    const unsigned char* src = source;

    for (unsigned int i = 0; i < size; i++) {
        dest[i] = src[i];
    }

    return destination;
}