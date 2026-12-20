#pragma once
#include <stddef.h>


#define HEAP_SIZE     64 * 1024 
#define HEAP_MAX_SIZE 128 * 1024
#define HEAP_CEILING  0xC0400000 // safe zone 
#define MIN_EFF_PLACE 8

#define ALIGNMENT     8U
#define ALIGN_UP(val, align) (((val) + ((align) - 1U)) & ~((align) - 1U))

void* kmalloc(size_t size);

void heap_init();

void kfree(void* ptr);
