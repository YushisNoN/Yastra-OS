#include "include/commands.h"
#include "include/syscall.h"

int string_equal(const char* a, const char* b) {
    while (*a && *b) {
        if (*a != *b) {
            return 0;
        }
        a++;
        b++;
    }

    return *a == *b;
}

void command_help(void) {
    user_print(
        "Files and directories\n"
        "  ls [path]          List a directory (current directory by default)\n"
        "  cd [path]          Change directory (root by default)\n"
        "  mkdir path         Create a directory\n"
        "  cat path           Display a file\n"
        "  write path [text]  Create or replace a file\n"
        "  run path [path]    Run one or two ELF programs and wait for them\n"
        "\n"
        "System\n"
        "  help               Show this list\n"
        "  about              Show system information\n"
        "  version            Show the version\n"
        "  uptime             Show elapsed time since boot\n"
        "  clear              Clear the screen\n"
        "  exit               End the shell session\n"
        "  module             Show module commands\n"
        "  console vga|serial Select the active console\n"
        "\n"
        "Paths can be absolute (/docs) or relative (docs, ..).\n"
    );
}

void command_about(void) {
    user_print("MyOS\n");
    user_print("Modular x86 operating system.\n");
}

void command_clear(void) {
    user_clear();
}

void command_uptime(void) {
    user_print("Uptime: ");
    user_print_uint(user_uptime());
    user_print(" seconds\n");
}

void command_version(void) {
    user_print("MyOS v0.1\n");
}

void command_exit(void) {
    user_exit();
}

void command_ls(const char* path) {
    int fd = user_open(path, FS_OPEN_READ);
    if (fd < 0) {
        user_print("ls: cannot open path\n");
        return;
    }

    fs_dirent_t entry;
    int status;
    while ((status = user_readdir(fd, &entry)) > 0) {
        user_print(entry.name);
        if (entry.type == FS_ENTRY_DIRECTORY) {
            user_write('/');
        }
        user_write('\n');
    }
    user_close(fd);
    if (status < 0) {
        user_print("ls: cannot list directory\n");
    }
}

void command_mkdir(const char* path) {
    if (!*path) {
        user_print("Usage: mkdir path\n");
    } else if (user_mkdir(path) != 0) {
        user_print("mkdir: cannot create directory\n");
    }
}

void command_cat(const char* path) {
    if (!*path) {
        user_print("Usage: cat path\n");
        return;
    }
    int fd = user_open(path, FS_OPEN_READ);
    if (fd < 0) {
        user_print("cat: cannot open file\n");
        return;
    }

    char buffer[64];
    int count;
    char last = '\n';
    while ((count = user_file_read(fd, buffer, sizeof(buffer))) > 0) {
        for (int i = 0; i < count; i++) {
            user_write(buffer[i]);
        }
        last = buffer[count - 1];
    }
    user_close(fd);
    if (last != '\n') {
        user_write('\n');
    }
    if (count < 0) {
        user_print("cat: cannot read file\n");
    }
}

void command_write(const char* path, const char* text) {
    if (!*path) {
        user_print("Usage: write path [text]\n");
        return;
    }
    int fd = user_open(path, FS_OPEN_WRITE | FS_OPEN_CREATE | FS_OPEN_TRUNCATE);
    if (fd < 0) {
        user_print("write: cannot open file\n");
        return;
    }
    unsigned int length = 0;
    while (text[length]) {
        length++;
    }
    int written = user_file_write(fd, text, length);
    user_close(fd);
    if (written != (int)length) {
        user_print("write: cannot write file\n");
    }
}

void command_module(const char* action, const char* path) {
    static const struct {
        const char* name;
        const char* success;
        unsigned int operation;
    } actions[] = {
        {"load", "Module loaded\n", MODULE_LOAD},
        {"unload", "Module unloaded\n", MODULE_UNLOAD},
    };
    for (unsigned int i = 0; i < sizeof(actions) / sizeof(actions[0]); i++) {
        if (!string_equal(action, actions[i].name)) {
            continue;
        }
        if (actions[i].operation != MODULE_LOAD && *path) {
            break;
        }
        int result = user_module(actions[i].operation, *path ? path : "/modules/serial.ko");
        switch (result) {
            case MODULE_OK:
                user_print(actions[i].success);
                break;
            case MODULE_BUSY:
                user_print("module: console is active, select VGA first\n");
                break;
            case MODULE_INVALID_IMAGE:
                user_print("module: invalid or incompatible image\n");
                break;
            case MODULE_ALREADY_LOADED:
                user_print("module: already loaded\n");
                break;
            default:
                user_print("module: unavailable for this operation\n");
                break;
        }
        return;
    }
    user_print("module load [path] | unload\n");
}

void command_console(const char* output) {
    if (string_equal(output, "vga")) {
        user_console(CONSOLE_VGA);
        user_print("Console: VGA\n");
    } else if (string_equal(output, "serial")) {
        if (user_console(CONSOLE_SERIAL) == 0) {
            user_print("Console: COM1\n");
        } else {
            user_print("console: load the serial module first\n");
        }
    } else {
        user_print("Usage: console vga|serial\n");
    }
}

void command_run(const char* first, const char* second) {
    const char* paths[] = {first, second};
    int pids[2];
    unsigned int started = 0;
    for (unsigned int i = 0; i < 2 && paths[i]; i++) {
        int pid = user_spawn(paths[i]);
        if (pid < 0) {
            user_print("run: cannot start ");
            user_print(paths[i]);
            user_write('\n');
            break;
        }
        pids[started++] = pid;
    }

    for (unsigned int i = 0; i < started; i++) {
        int status;
        int pid = pids[i];
        if (user_wait(pid, &status) < 0) {
            user_print("run: cannot wait for PID ");
            user_print_uint((unsigned int)pid);
        } else {
            user_print("PID ");
            user_print_uint((unsigned int)pid);
            user_print(" exited with status ");
            if (status < 0) {
                user_write('-');
                user_print_uint(0U - (unsigned int)status);
            } else {
                user_print_uint((unsigned int)status);
            }
        }
        user_write('\n');
    }
}
