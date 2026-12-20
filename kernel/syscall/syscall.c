#include "kernel/process/process.h"
#include "kernel/syscall/syscall.h"
#include "drivers/keyboard/keyboard.h"
#include "kernel/process/scheduler.h"
#include "print.h"
#include "kernel/pit.h"
#include "kernel/fs/ramfs.h"
#include "kernel/fs/disk.h"
#include "kernel/module/module.h"
#include "kernel/console.h"
#include "memory/paging.h"
#include "memory/heap.h"
#include "string.h"

#define USER_PROGRAM_FILE_LIMIT (32U * 1024U)

static process_t* keyboard_wait_head;
static process_t* keyboard_wait_tail;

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
    node->open_count++;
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
    file->node->open_count--;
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

static int spawn_file(unsigned int user_path) {
    char path[FS_PATH_MAX];
    if (!copy_user_path(path, user_path)) {
        return -1;
    }
    vfs_node_t* file = vfs_lookup_path(ramfs_root(), path);
    if (!file || file->type != VFS_NODE_FILE || !file->size ||
        file->size > USER_PROGRAM_FILE_LIMIT) {
        return -1;
    }

    unsigned int size = file->size;
    unsigned char* program = kmalloc(size);
    if (!program) {
        return -1;
    }
    int pid = -1;
    if (vfs_read(file, 0, program, size) == (int)size) {
        pid = process_spawn(program, size, file->name);
    }
    kfree(program);
    return pid;
}

static int wait_for_child(unsigned int pid, unsigned int user_status) {
    if (user_status && !paging_user_range(user_status, sizeof(int), 1)) {
        return -1;
    }
    int status;
    int result = process_wait(pid, &status);
    if (result >= 0 && user_status) {
        memcpy((void*)user_status, &status, sizeof(status));
    }
    return result;
}

static int copy_process_info(unsigned int after_pid, unsigned int user_info) {
    process_info_t info;
    if (!paging_user_range(user_info, sizeof(info), 1)) {
        return -1;
    }
    int result = process_get_info(after_pid, &info);
    if (result > 0) {
        memcpy((void*)user_info, &info, sizeof(info));
    }
    return result;
}

static int module_syscall(unsigned int operation, unsigned int argument, unsigned int output) {
    if (!current_process) {
        return MODULE_UNAVAILABLE;
    }
    switch (operation) {
        case MODULE_LOAD:
        case MODULE_UNLOAD: {
            char path[FS_PATH_MAX];
            if (!copy_user_path(path, argument)) {
                return MODULE_UNAVAILABLE;
            }
            return operation == MODULE_LOAD ? module_load_available(path) : module_unload_available(path);
        }
        case MODULE_AVAILABLE_INFO:
        case MODULE_ACTIVE_INFO: {
            module_info_t info;
            if (!paging_user_range(output, sizeof(info), 1)) {
                return -1;
            }
            int result = module_get_info(operation, argument, &info);
            if (result > 0) {
                memcpy((void*)output, &info, sizeof(info));
            }
            return result;
        }
        default:
            return MODULE_UNAVAILABLE;
    }
}

int syscall_handler(unsigned int syscall_number, unsigned int arg1,
                    unsigned int arg2, unsigned int arg3) {
    switch(syscall_number) {
        case SYS_EXIT:
            process_exit((int)arg1);
            return 0;

        case SYS_WRITE:
            putchar((char)arg1);
            return 0;
        
        case SYS_READ: {
            int c;
            while ((c = keyboard_buffer_pop()) < 0) {
                if (keyboard_wait_tail) {
                    keyboard_wait_tail->keyboard_next = current_process;
                } else {
                    keyboard_wait_head = current_process;
                }
                keyboard_wait_tail = current_process;
                scheduler_block_current();
            }
            return c;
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
            return module_syscall(arg1, arg2, arg3);
        case SYS_SPAWN:
            return spawn_file(arg1);
        case SYS_WAIT:
            return wait_for_child(arg1, arg2);
        case SYS_GETPID:
            return current_process ? (int)current_process->pid : -1;
        case SYS_CONSOLE:
            return console_select(arg1);
        case SYS_SCHEDULER:
            return scheduler_policy(arg1);
        case SYS_PROCESS_INFO:
            return copy_process_info(arg1, arg2);
        case SYS_STORAGE:
            if (arg1 == STORAGE_MOUNT) {
                return disk_mount();
            }
            if (arg1 == STORAGE_UNMOUNT) {
                return disk_unmount();
            }
            return MODULE_UNAVAILABLE;
        default:
            return -1;
    }
}

void syscall_wake_reader(void) {
    process_t* reader = keyboard_wait_head;
    if (reader) {
        keyboard_wait_head = reader->keyboard_next;
        if (!keyboard_wait_head) {
            keyboard_wait_tail = NULL;
        }
        reader->keyboard_next = NULL;
        scheduler_unblock(reader);
    }
}

int syscall_reader_waiting(void) {
    return keyboard_wait_head != NULL;
}
