#pragma once
#ifndef PROCESS_H
#define PROCESS_H
#include "memory/address_space.h"
#include "memory/pmm.h"
#include "kernel/fs/vfs.h"
#include "uapi/syscall.h"

#define KERNEL_STACK_BASE 0xFF901000
#define KERNEL_STACK_SLOT (2 * PAGE_SIZE)
#define KERNEL_STACK_LIMIT 64

#define USER_CODE_BASE    0x00400000
#define USER_STACK_BASE   0xBFFFF000
#define USER_STACK_TOP    0xC0000000
#define PROCESS_FILE_LIMIT 16

typedef enum {
    PROCESS_KERNEL,
    PROCESS_USER
} process_type_t;

typedef struct process_page {
    unsigned int virtual_address;
    unsigned int physical_address;
    struct process_page* next;
} process_page_t;

typedef struct {
    vfs_node_t* node;
    unsigned int offset;
    unsigned int flags;
} process_file_t;

typedef struct process {
    unsigned int pid;
    process_state_t state;
    process_type_t type;

    address_space_t address_space;
    process_page_t* user_pages;
    process_file_t files[PROCESS_FILE_LIMIT];
    
    unsigned int kernel_stack;
    unsigned int kernel_stack_physical;
    unsigned int kernel_stack_top;
    unsigned int entry_point;
    unsigned int saved_kernel_esp;

    struct process* next;
    struct process* parent;
    struct process* children;
    struct process* sibling;
    struct process* keyboard_next;
    unsigned int waiting_pid;
    int exit_status;
    struct process* all_next;
    char name[PROCESS_NAME_MAX];
    unsigned int ready_since;
    unsigned int last_slice_ticks;
    unsigned int cpu_ticks;
    unsigned int rr_dispatches;
    unsigned int yastra_dispatches;
    int woke_from_block;
} process_t;



process_t *process_create(unsigned int entry_point);
extern process_t *current_process;

void process_switch_to(process_t *process);
void process_exit(int status);
process_t* process_create_user(const unsigned char* program, unsigned int size, const char* name);
int process_spawn(const unsigned char* program, unsigned int size, const char* name);
int process_wait(unsigned int pid, int* status);
void process_reap_terminated(void);
int process_get_info(unsigned int after_pid, process_info_t* info);

int process_allocate_user_page(process_t* process, unsigned int virtual_address, unsigned int flags);
unsigned int process_get_user_page(process_t* process, unsigned int virtual_address);
int process_copy_to_user(process_t* process, unsigned int destination, const void* source, unsigned int size);
int process_copy_from_user(process_t* process, void* destination, unsigned int source, unsigned int size);
int process_zero_user(process_t* process, unsigned int destination, unsigned int size);
void process_free_user_pages(process_t* process);
process_t* process_create_idle(void);

#endif
