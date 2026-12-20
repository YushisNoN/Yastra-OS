#pragma once

#include "uapi/syscall.h"

static inline int user_syscall(unsigned int number, unsigned int arg1,
                               unsigned int arg2, unsigned int arg3) {
    int result;
    __asm__ volatile("int $0x80" : "=a"(result)
                     : "a"(number), "b"(arg1), "c"(arg2), "d"(arg3) : "memory", "cc");
    return result;
}

static inline void user_exit_status(int status) {
    user_syscall(SYS_EXIT, (unsigned int)status, 0, 0);
}

static inline void user_exit(void) {
    user_exit_status(0);
}

static inline void user_write(char c) {
    __asm__ volatile ("int $0x80":: "a"(SYS_WRITE), "b"((unsigned int)c): "memory");
}

static inline void user_print(const char* str) {
    while(*str) {
        user_write(*str++);
    }
}

static inline void user_print_uint(unsigned int value) {
    char digits[10];
    unsigned int count = 0;
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    while (count) {
        user_write(digits[--count]);
    }
}

static inline int user_read(void) {
    int result;
    __asm__ volatile("int $0x80": "=a"(result): "a"(SYS_READ): "memory");
    return result;
}

static inline void user_clear(void) {
    __asm__ volatile("int $0x80":: "a"(SYS_CLEAR): "memory");
}

static inline unsigned int user_uptime(void) {
    return (unsigned int)user_syscall(SYS_UPTIME, 0, 0, 0);
}

static inline int user_open(const char* path, unsigned int flags) {
    return user_syscall(SYS_OPEN, (unsigned int)path, flags, 0);
}

static inline int user_file_read(int fd, void* buffer, unsigned int size) {
    return user_syscall(SYS_FILE_READ, fd, (unsigned int)buffer, size);
}

static inline int user_file_write(int fd, const void* buffer, unsigned int size) {
    return user_syscall(SYS_FILE_WRITE, fd, (unsigned int)buffer, size);
}

static inline int user_close(int fd) {
    return user_syscall(SYS_CLOSE, fd, 0, 0);
}

static inline int user_readdir(int fd, fs_dirent_t* entry) {
    return user_syscall(SYS_READDIR, fd, (unsigned int)entry, 0);
}

static inline int user_mkdir(const char* path) {
    return user_syscall(SYS_MKDIR, (unsigned int)path, 0, 0);
}

static inline int user_module(unsigned int operation, const char* path) {
    return user_syscall(SYS_MODULE, operation, (unsigned int)path, 0);
}

static inline int user_module_info(unsigned int operation, unsigned int index, module_info_t* info) {
    return user_syscall(SYS_MODULE, operation, index, (unsigned int)info);
}

static inline int user_storage(unsigned int operation) {
    return user_syscall(SYS_STORAGE, operation, 0, 0);
}

static inline int user_console(unsigned int output) {
    return user_syscall(SYS_CONSOLE, output, 0, 0);
}

static inline int user_spawn(const char* path) {
    return user_syscall(SYS_SPAWN, (unsigned int)path, 0, 0);
}

static inline int user_wait(int pid, int* status) {
    return user_syscall(SYS_WAIT, (unsigned int)pid, (unsigned int)status, 0);
}

static inline int user_getpid(void) {
    return user_syscall(SYS_GETPID, 0, 0, 0);
}

static inline int user_scheduler(unsigned int mode) {
    return user_syscall(SYS_SCHEDULER, mode, 0, 0);
}

static inline int user_process_info(unsigned int after_pid, process_info_t* info) {
    return user_syscall(SYS_PROCESS_INFO, after_pid, (unsigned int)info, 0);
}
