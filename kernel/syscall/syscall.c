#include "kernel/process/process.h"
#include "kernel/syscall/syscall.h"
#include "drivers/keyboard/keyboard.h"
#include "kernel/process/scheduler.h"
#include "print.h"
#include "kernel/pit.h"
#include "kernel/fs/ramfs.h"
#include "kernel/module/module.h"
#include "memory/paging.h"
#include "string.h"

static process_t* keyboard_waiting_process = NULL;

static int copy_user_path(char path[FS_PATH_MAX], unsigned int address) {
    for (unsigned int i = 0; i < FS_PATH_MAX; i++) {
        if (!paging_user_range(address + i, 1, 0)) {
            return 0;
        }
        path[i] = *(const char*)(address + i);
        if (!path[i]) {
            return i != 0;
        }
    }
    return 0;
}

static process_file_t* get_file(unsigned int fd) {
    if (!current_process || fd >= PROCESS_FILE_LIMIT || !current_process->files[fd].node) {
        return NULL;
    }
    return &current_process->files[fd];
}

static int file_open(unsigned int user_path, unsigned int flags) {
    const unsigned int access = FS_OPEN_READ | FS_OPEN_WRITE;
    const unsigned int modifiers = FS_OPEN_CREATE | FS_OPEN_TRUNCATE;
    if (!current_process || !(flags & access) || (flags & ~(access | modifiers)) ||
        ((flags & modifiers) && !(flags & FS_OPEN_WRITE))) {
        return -1;
    }

    char path[FS_PATH_MAX];
    if (!copy_user_path(path, user_path)) {
        return -1;
    }

    unsigned int fd = 0;
    while (fd < PROCESS_FILE_LIMIT && current_process->files[fd].node) {
        fd++;
    }
    if (fd == PROCESS_FILE_LIMIT) {
        return -1;
    }

    vfs_node_t* root = ramfs_root();
    vfs_node_t* node = vfs_lookup_path(root, path);
    if (!node && (flags & FS_OPEN_CREATE)) {
        node = vfs_create_path(root, path, VFS_NODE_FILE);
    }
    if (!node || (node->type == VFS_NODE_DIRECTORY && flags != FS_OPEN_READ) ||
        (node->read_only && (flags & FS_OPEN_WRITE))) {
        return -1;
    }
    if ((flags & FS_OPEN_TRUNCATE) && vfs_truncate(node) != 0) {
        return -1;
    }

    current_process->files[fd] = (process_file_t){ .node = node, .flags = flags };
    return (int)fd;
}

static int file_transfer(unsigned int fd, unsigned int buffer, unsigned int size, int writing) {
    process_file_t* file = get_file(fd);
    unsigned int access = writing ? FS_OPEN_WRITE : FS_OPEN_READ;
    if (!file || file->node->type != VFS_NODE_FILE || !(file->flags & access) ||
        size > 0x7FFFFFFFU || !paging_user_range(buffer, size, !writing)) {
        return -1;
    }
    if (size == 0) {
        return 0;
    }

    int count;
    if (writing) {
        count = vfs_write(file->node, file->offset, (const void*)buffer, size);
    } else {
        count = vfs_read(file->node, file->offset, (void*)buffer, size);
    }
    if (count > 0) {
        file->offset += (unsigned int)count;
    }
    return count;
}

static int file_close(unsigned int fd) {
    process_file_t* file = get_file(fd);
    if (!file) {
        return -1;
    }
    *file = (process_file_t){0};
    return 0;
}

static int file_readdir(unsigned int fd, unsigned int result) {
    process_file_t* file = get_file(fd);
    if (!file || !paging_user_range(result, sizeof(fs_dirent_t), 1)) {
        return -1;
    }
    fs_dirent_t entry;
    int status = vfs_readdir(file->node, file->offset, &entry);
    if (status > 0) {
        memcpy((void*)result, &entry, sizeof(entry));
        file->offset++;
    }
    return status;
}

static int module_syscall(unsigned int operation, unsigned int user_path) {
    if (!current_process) {
        return MODULE_UNAVAILABLE;
    }
    int* handle = &current_process->module_handle;
    switch (operation) {
        case MODULE_LOAD: {
            char path[FS_PATH_MAX];
            if (!copy_user_path(path, user_path)) {
                return MODULE_UNAVAILABLE;
            }
            return hello_module_load(vfs_lookup_path(ramfs_root(), path));
        }
        case MODULE_UNLOAD:
            return hello_module_unload();
        case MODULE_OPEN:
            return module_acquire(handle);
        case MODULE_CALL:
            return module_call(*handle);
        case MODULE_CLOSE:
            return module_release(handle);
        default:
            return MODULE_UNAVAILABLE;
    }
}

int syscall_handler(unsigned int syscall_number, unsigned int arg1,
                    unsigned int arg2, unsigned int arg3) {
    switch(syscall_number) {
        case SYS_EXIT:
            process_exit();
            return 0;

        case SYS_WRITE:
            putchar((char)arg1);
            return 0;
        
        case SYS_READ: {
            int c;

            while (1) {
                keyboard_waiting_process = current_process;

                c = keyboard_buffer_pop();

                if (c >= 0) {
                    keyboard_waiting_process = NULL;
                    return c;
                }

                if (keyboard_buffer_pop() >= 0) {
                    continue;
                }

                scheduler_block_current();
            }
        }
        case SYS_CLEAR:
            clear_screen();
            return 0;

        case SYS_UPTIME: {
            unsigned int freq = get_freq();
            if (freq == 0) {
                return 0;
            }
            return pit_get_ticks() / freq;
        }
        case SYS_OPEN:
            return file_open(arg1, arg2);
        case SYS_FILE_READ:
            return file_transfer(arg1, arg2, arg3, 0);
        case SYS_FILE_WRITE:
            return file_transfer(arg1, arg2, arg3, 1);
        case SYS_CLOSE:
            return file_close(arg1);
        case SYS_READDIR:
            return file_readdir(arg1, arg2);
        case SYS_MKDIR: {
            char path[FS_PATH_MAX];
            if (!copy_user_path(path, arg1)) {
                return -1;
            }
            return vfs_create_path(ramfs_root(), path, VFS_NODE_DIRECTORY) ? 0 : -1;
        }
        case SYS_MODULE:
            return module_syscall(arg1, arg2);
        default:
            return -1;
    }
}

void syscall_wake_reader(void) {
    if(keyboard_waiting_process) {
        scheduler_unblock(keyboard_waiting_process);
        keyboard_waiting_process = NULL;
    }
}

int syscall_reader_waiting(void) {
    return keyboard_waiting_process != NULL;
}
