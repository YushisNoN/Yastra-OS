#include "memory/heap.h"
#include <stddef.h>
#include "limits.h"
#include "print.h"

extern unsigned char _kernel_end[];
extern unsigned char _kernel_virtual_end[];


struct block_header {
    unsigned int size;
    unsigned char is_free;

    struct block_header* prev;
    struct block_header* next;
};
static struct block_header* heap_head = NULL;

unsigned int heap_start = 0;
unsigned int  heap_end = 0;

void heap_init() {
    if(NULL != heap_head) {
        return;
    }
    unsigned int start = ALIGN_UP((unsigned int)_kernel_virtual_end, ALIGNMENT);
    if(start >= HEAP_CEILING) {
        return;
    }

    unsigned int max_span = HEAP_CEILING - start;
    unsigned int pool_size = (max_span < HEAP_MAX_SIZE) ? max_span: HEAP_MAX_SIZE;

    if(pool_size <= sizeof(struct block_header)) {
        return;
    }

    heap_head = (struct block_header*)start;
    
    heap_head->size = pool_size - (sizeof(struct block_header));
    heap_head->is_free = 1;
    heap_head->prev = 0;
    heap_head->next = 0;

    heap_start = start;
    heap_end = start + pool_size;
    kprintf("Heap init\n");
} 

static struct block_header* find_free_block(size_t size) {
    struct block_header* heap_ptr = heap_head;
    while(NULL != heap_ptr) {
        if(heap_ptr->is_free && heap_ptr->size >= size) {
            return heap_ptr;
        }
        heap_ptr = heap_ptr->next;
    }
    return NULL;
}

static void split_block(struct block_header* block_ptr, size_t size) {

    if(NULL == block_ptr) {
        return;
    }

    if(block_ptr->is_free == 0) {
        return;
    }

    if(size > block_ptr->size) {
        return;
    }

    size_t original_size = block_ptr->size;

    unsigned int header = ALIGN_UP(sizeof(struct block_header), ALIGNMENT);
    if(header > block_ptr->size - size) {
        return;
    }

    unsigned int new_block_start = ALIGN_UP((unsigned int)(((unsigned int)block_ptr + header + size)), ALIGNMENT);

    size_t new_size = original_size - header - size;
    if(new_size < MIN_EFF_PLACE) {
        return;
    }

    struct block_header* new_block = (struct block_header*)new_block_start;
    struct block_header* old_block_next = block_ptr->next;

    new_block->prev = block_ptr;
    new_block->is_free = 1;
    new_block->next = old_block_next;
    new_block->size = new_size;

    block_ptr->size = size;
    block_ptr->next = new_block;

    if(old_block_next != NULL) {
        old_block_next->prev = new_block;
    }
}

static int merge_with_next(struct block_header* block_ptr) {
    if(NULL == block_ptr) {
        return 0;
    }
    if(block_ptr->is_free == 0) {
        return 0;
    }

    struct block_header* next_block_ptr = block_ptr->next;

    if(NULL == next_block_ptr) {
        return 0;
    }

    if(next_block_ptr->is_free == 0) {
        return 0;
    }

    unsigned int header = ALIGN_UP(sizeof(struct block_header), ALIGNMENT);

    if((unsigned int)block_ptr + header + block_ptr->size != (unsigned int)block_ptr->next) {
        return 0;
    }

    unsigned int new_size = block_ptr->size + next_block_ptr->size + header;
    
    block_ptr->size = new_size;
    block_ptr->next = next_block_ptr->next;
    if(NULL != next_block_ptr->next) 
    {
        
        next_block_ptr->next->prev = block_ptr;
    }
    return 1;
}

void* kmalloc(size_t size) {
    if(size == 0 || size > MY_UINT_MAX - (ALIGNMENT - 1)) {
        return NULL;
    }

    size = ALIGN_UP(size, ALIGNMENT);

    struct block_header* free_block = find_free_block(size);
    if(NULL == free_block) {
        return NULL;
    }
    split_block(free_block, size);
    free_block->is_free = 0;
    return (void*)((unsigned char*)free_block + sizeof(struct block_header));
}

void kfree(void* ptr) {
    if(NULL == ptr) {
        return;
    }

    if((unsigned int)ptr < heap_start || (unsigned int)ptr >= heap_end) {
        return;
    }

    struct block_header* block_ptr = heap_head;
    int is_block_found = 0;
    while(NULL != block_ptr) {
        if((unsigned char*)block_ptr + sizeof(struct block_header)== ptr) {
            is_block_found = 1;
            break;
        }
        block_ptr = block_ptr->next;
    }
    if(is_block_found == 0) {
        return;
    }

    if(block_ptr->is_free) {
        return;
    }
    block_ptr->is_free = 1;
    
    if(merge_with_next(block_ptr->prev)) {
        block_ptr = block_ptr->prev;
    }
    merge_with_next(block_ptr);
}

