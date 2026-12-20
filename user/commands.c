#include "include/commands.h"
#include "include/syscall.h"
#include "include/about_portrait.h"

#define YASTRA_VERSION "0.1"

static void print_column(const char* text, unsigned int width);
static void print_number_column(unsigned int number, unsigned int width);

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
        "  run path [path] [&]  Run ELF programs, use & for background\n"
        "  wait PID             Wait for a child and collect its exit status\n"
        "\n"
        "System\n"
        "  help               Show this list\n"
        "  about              Show system information\n"
        "  version            Show the version\n"
        "  uptime             Show elapsed time since boot\n"
        "  clear              Clear the screen\n"
        "  exit               End the shell session\n"
        "  module list        List available modules\n"
        "  module help name   Show a module's commands\n"
        "  mps                List active modules and their IDs\n"
        "  mount /disk        Mount the data disk read-only\n"
        "  umount /disk       Unmount the data disk\n"
        "  console vga|serial Select the active console\n"
        "  sheduler [1|2]     Show or select round-robin (1) or Yastra (2)\n"
        "  ps                 List processes, states and CPU counters\n"
        "\n"
        "Paths can be absolute (/docs) or relative (docs, ..).\n"
    );
}

void command_about(void) {
    static const char* const info[] = {
        "Yastra OS",
        "---------",
        "Version       " YASTRA_VERSION,
        "Architecture  x86 (32-bit)",
        "ITMO Operating Systems course",
        "ELF32 kernel modules",
        "Round-robin / Yastra scheduler",
        "RAMFS / read-only USTAR",
        "VGA / COM1 consoles",
    };

    const int serial = user_console(CONSOLE_QUERY) == CONSOLE_SERIAL;
    const char* const* portrait = serial ? about_portrait_braille : about_portrait_ascii;
    const unsigned int portrait_rows = serial
        ? sizeof(about_portrait_braille) / sizeof(about_portrait_braille[0])
        : sizeof(about_portrait_ascii) / sizeof(about_portrait_ascii[0]);
    const unsigned int art_column = serial ? 46 : 40;
    const unsigned int info_rows = sizeof(info) / sizeof(info[0]);
    const unsigned int first_info = (portrait_rows - info_rows) / 2;
    for (unsigned int i = 0; i < portrait_rows; i++) {
        const char* art = portrait[i];
        if (i >= first_info && i - first_info < info_rows) {
            print_column(art, art_column);
            user_print(info[i - first_info]);
        } else {
            user_print(art);
        }
        user_write('\n');
    }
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
    user_print("MyOS v" YASTRA_VERSION "\n");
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

static void list_modules(unsigned int operation) {
    const unsigned int name_width = MODULE_NAME_MAX - 1;
    const unsigned int id_width = 10;
    const unsigned int state_width = 9;
    const int active_only = operation == MODULE_ACTIVE_INFO;
    module_info_t info;
    unsigned int index = 0;
    int result;
    if (active_only) {
        print_column("ID", id_width);
        print_column("NAME", name_width);
        user_print("ABI\n");
    } else {
        print_column("NAME", name_width);
        print_column("STATE", state_width);
        user_print("PATH\n");
    }
    while ((result = user_module_info(operation, index, &info)) > 0) {
        if (active_only) {
            print_number_column(info.id, id_width);
            print_column(info.name, name_width);
            user_print_uint(info.version);
        } else {
            print_column(info.name, name_width);
            print_column(info.id ? "active" : "available", state_width);
            user_print(info.path);
        }
        user_write('\n');
        index++;
    }
    if (result < 0) {
        user_print("module: cannot read registry\n");
    } else if (!index) {
        user_print(operation == MODULE_ACTIVE_INFO ? "No active modules\n" : "No available modules\n");
    }
}

void command_mps(void) {
    list_modules(MODULE_ACTIVE_INFO);
}

static void module_help(const char* name) {
    module_info_t info;
    for (unsigned int index = 0; user_module_info(MODULE_AVAILABLE_INFO, index, &info) > 0; index++) {
        if (string_equal(name, info.name)) {
            user_print(info.help);
            return;
        }
    }
    user_print("module: unknown module, see module list\n");
}

void command_module(const char* action, const char* module) {
    if (string_equal(action, "list") && !*module) {
        list_modules(MODULE_AVAILABLE_INFO);
        return;
    }
    if (string_equal(action, "help") && *module) {
        module_help(module);
        return;
    }
    int loading = string_equal(action, "load");
    if (!loading && !string_equal(action, "unload")) {
        user_print("module list | help name | load [name|path] | unload [name]\n");
        return;
    }

    const char* name = *module ? module : "serial";
    int result = user_module(loading ? MODULE_LOAD : MODULE_UNLOAD, name);
    switch (result) {
        case MODULE_OK:
            user_print(loading ? "Module loaded\n" : "Module unloaded\n");
            break;
        case MODULE_BUSY:
            user_print("module: busy, see module help ");
            user_print(name);
            user_write('\n');
            break;
        case MODULE_INVALID_IMAGE:
            user_print("module: could not initialize device or load image\n");
            break;
        case MODULE_ALREADY_LOADED:
            user_print("module: already loaded\n");
            break;
        default:
            user_print("module: unavailable for this operation\n");
            break;
    }
}

void command_storage(const char* path, int unmount) {
    if (!string_equal(path, "/disk")) {
        user_print(unmount ? "Usage: umount /disk\n" : "Usage: mount /disk\n");
        return;
    }
    int result = user_storage(unmount ? STORAGE_UNMOUNT : STORAGE_MOUNT);
    if (result == MODULE_OK) {
        user_print(unmount ? "Disk unmounted\n" : "Disk mounted read-only at /disk\n");
    } else if (result == MODULE_BUSY) {
        user_print("disk: busy\n");
    } else if (result == MODULE_INVALID_IMAGE) {
        user_print("disk: invalid or unsupported ustar image\n");
    } else {
        user_print(unmount ? "disk: not mounted\n" : "disk: load the ata module first\n");
    }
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

static void print_exit_status(int pid) {
    int status;
    if (user_wait(pid, &status) < 0) {
        user_print("wait: cannot wait for PID ");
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

void command_run(const char* first, const char* second, int background) {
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
        if (background) {
            user_print("Started PID ");
            user_print_uint((unsigned int)pids[i]);
            user_write('\n');
        } else {
            print_exit_status(pids[i]);
        }
    }
}

void command_wait(const char* argument) {
    unsigned int pid = 0;
    while (*argument >= '0' && *argument <= '9') {
        unsigned int digit = (unsigned int)(*argument++ - '0');
        if (pid > (0x7FFFFFFFU - digit) / 10U) {
            user_print("Usage: wait PID\n");
            return;
        }
        pid = pid * 10U + digit;
    }
    if (!pid || *argument) {
        user_print("Usage: wait PID\n");
        return;
    }
    print_exit_status((int)pid);
}

static void print_scheduler(int mode) {
    user_print(mode == SCHEDULER_YASTRA ? "Scheduler: 2 (Yastra)\n"
                                        : "Scheduler: 1 (round-robin)\n");
}

void command_sheduler(const char* argument) {
    unsigned int mode = SCHEDULER_QUERY;
    if (*argument) {
        if ((argument[0] != '1' && argument[0] != '2') || argument[1]) {
            user_print("Usage: sheduler [1|2]\n");
            return;
        }
        mode = (unsigned int)(argument[0] - '0');
    }
    print_scheduler(user_scheduler(mode));
}

static void print_column(const char* text, unsigned int width) {
    while (*text) {
        // ASCII and Braille occupy one cell per code point, not per UTF-8 byte.
        if (width && ((unsigned char)*text & 0xC0) != 0x80) {
            width--;
        }
        user_write(*text++);
    }
    while (width) {
        user_write(' ');
        width--;
    }
    user_write(' ');
}

static void print_number_column(unsigned int number, unsigned int width) {
    user_print_uint(number);
    unsigned int digits = 1;
    while (number >= 10) {
        number /= 10;
        digits++;
    }
    while (digits < width) {
        user_write(' ');
        digits++;
    }
    user_write(' ');
}

void command_ps(void) {
    static const char* const states[] = {"ready", "running", "blocked", "exited"};
    print_scheduler(user_scheduler(SCHEDULER_QUERY));
    print_column("PID", 5);
    print_column("PPID", 5);
    print_column("STATE", 8);
    print_column("TICKS", 7);
    print_column("RR", 6);
    print_column("YASTRA", 7);
    user_print("NAME\n");

    unsigned int after_pid = 0;
    process_info_t info;
    int result;
    while ((result = user_process_info(after_pid, &info)) > 0) {
        print_number_column(info.pid, 5);
        print_number_column(info.parent_pid, 5);
        print_column(info.state <= PROCESS_TERMINATED ? states[info.state] : "unknown", 8);
        print_number_column(info.cpu_ticks, 7);
        print_number_column(info.rr_dispatches, 6);
        print_number_column(info.yastra_dispatches, 7);
        user_print(info.name);
        user_write('\n');
        after_pid = info.pid;
    }
    if (result < 0) {
        user_print("ps: cannot read process information\n");
    }
}
