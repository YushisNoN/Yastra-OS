#include "shell.h"
#include "syscall.h"
#include "include/commands.h"

static int is_space(char c) {
    return c == ' ' || c == '\t';
}

static char* next_word(char** rest) {
    char* word = *rest;
    while (is_space(*word)) {
        word++;
    }
    char* end = word;
    while (*end && !is_space(*end)) {
        end++;
    }
    if (*end) {
        *end++ = '\0';
    }
    while (is_space(*end)) {
        end++;
    }
    *rest = end;
    return word;
}

static int is_directory(const char* path) {
    int fd = user_open(path, FS_OPEN_READ);
    if (fd < 0) {
        return 0;
    }
    fs_dirent_t entry;
    int status = user_readdir(fd, &entry);
    user_close(fd);
    return status >= 0;
}

static int resolve_path(const char* path, const char* current_directory,
                        char result[FS_PATH_MAX]) {
    unsigned int length = 1;
    result[0] = '/';
    if (*path != '/') {
        while (current_directory[length]) {
            result[length] = current_directory[length];
            length++;
        }
    }
    result[length] = '\0';

    while (*path == '/') {
        path++;
    }
    while (*path) {
        const char* component = path;
        while (*path && *path != '/') {
            path++;
        }
        unsigned int size = (unsigned int)(path - component);
        int trailing_slash = *path == '/';
        while (*path == '/') {
            path++;
        }
        if (component[0] == '.' && (size == 1 || (size == 2 && component[1] == '.'))) {
            if (!is_directory(result)) {
                return 0;
            }
            if (size == 2 && length > 1) {
                while (length > 1 && result[length - 1] != '/') {
                    length--;
                }
                if (length > 1) {
                    length--;
                }
                result[length] = '\0';
            }
            continue;
        }
        if (size >= FS_NAME_MAX || length + (length > 1) + size >= FS_PATH_MAX) {
            return 0;
        }
        if (length > 1) {
            result[length++] = '/';
        }
        for (unsigned int i = 0; i < size; i++) {
            result[length++] = component[i];
        }
        result[length] = '\0';
        if (trailing_slash && !*path) {
            if (length + 1 >= FS_PATH_MAX) {
                return 0;
            }
            result[length++] = '/';
            result[length] = '\0';
        }
    }
    return 1;
}

void shell_prompt(const char* current_directory) {
    user_print("MyOS:");
    user_print(current_directory);
    user_print("> ");
}

static void change_directory(const char* path, char* current_directory) {
    if (!is_directory(path)) {
        user_print("cd: cannot open directory\n");
        return;
    }
    unsigned int length = 0;
    while (path[length]) {
        current_directory[length] = path[length];
        length++;
    }
    if (length > 1 && current_directory[length - 1] == '/') {
        length--;
    }
    current_directory[length] = '\0';
}

void shell_execute(char* line, char* current_directory) {
    char* end = line;
    for (char* cursor = line; *cursor; cursor++) {
        if (!is_space(*cursor)) {
            end = cursor + 1;
        }
    }
    *end = '\0';

    const char* cmd = next_word(&line);
    if (string_equal(cmd, "")) {
        return;
    }

    if (string_equal(cmd, "help")) {
        command_help();
    }
    else if (string_equal(cmd, "about")) {
        command_about();
    } 
    else if (string_equal(cmd, "clear")) {
        command_clear();
    }
    else if (string_equal(cmd, "uptime")) {
        command_uptime();
    }
    else if (string_equal(cmd, "version")) {
        command_version();
    }
    else if(string_equal(cmd, "exit")) {
        command_exit();
    }
    else if (string_equal(cmd, "console")) {
        const char* output = next_word(&line);
        command_console(*line ? "" : output);
    }
    else if (string_equal(cmd, "sheduler")) {
        const char* mode = next_word(&line);
        command_sheduler(*line ? "invalid" : mode);
    }
    else if (string_equal(cmd, "ps")) {
        if (*line) {
            user_print("Usage: ps\n");
        } else {
            command_ps();
        }
    }
    else if (string_equal(cmd, "wait")) {
        const char* pid = next_word(&line);
        command_wait(*line ? "" : pid);
    }
    else if (string_equal(cmd, "run")) {
        const char* first = next_word(&line);
        const char* second = next_word(&line);
        int background = string_equal(second, "&") || string_equal(line, "&");
        if (string_equal(second, "&")) {
            second = "";
        } else if (background) {
            line += 1;
        }
        char first_path[FS_PATH_MAX];
        char second_path[FS_PATH_MAX];
        if (!*first || string_equal(first, "&") || *line) {
            user_print("Usage: run path [path] [&]\n");
        } else if (!resolve_path(first, current_directory, first_path) ||
                   (*second && !resolve_path(second, current_directory, second_path))) {
            user_print("run: invalid path\n");
        } else {
            command_run(first_path, *second ? second_path : 0, background);
        }
    }
    else if (string_equal(cmd, "module")) {
        const char* action = next_word(&line);
        const char* argument = next_word(&line);
        char path[FS_PATH_MAX];
        int is_path = 0;
        for (const char* ch = argument; *ch; ch++) {
            if (*ch == '/') {
                is_path = 1;
            }
        }
        if (*line) {
            command_module("", "");
        } else if (!string_equal(action, "load") || !is_path) {
            command_module(action, argument);
        } else if (resolve_path(argument, current_directory, path)) {
            command_module(action, path);
        } else {
            user_print("module: invalid path\n");
        }
    }
    else if (string_equal(cmd, "mps")) {
        if (*line) {
            user_print("Usage: mps\n");
        } else {
            command_mps();
        }
    }
    else if (string_equal(cmd, "mount") || string_equal(cmd, "umount")) {
        const char* argument = next_word(&line);
        command_storage(*line ? "" : argument, string_equal(cmd, "umount"));
    }
    else if (string_equal(cmd, "write")) {
        const char* argument = next_word(&line);
        char path[FS_PATH_MAX];
        if (!*argument) {
            command_write(argument, line);
        } else if (resolve_path(argument, current_directory, path)) {
            command_write(path, line);
        } else {
            user_print("write: invalid path\n");
        }
    }
    else if (string_equal(cmd, "ls") || string_equal(cmd, "mkdir") ||
             string_equal(cmd, "cat") || string_equal(cmd, "cd")) {
        const char* argument = next_word(&line);
        char path[FS_PATH_MAX];
        if (*line) {
            user_print("Expected one path\n");
        } else if (string_equal(cmd, "cd")) {
            if (resolve_path(*argument ? argument : "/", current_directory, path)) {
                change_directory(path, current_directory);
            } else {
                user_print("cd: invalid path\n");
            }
        } else if (!*argument && !string_equal(cmd, "ls")) {
            if (string_equal(cmd, "mkdir")) {
                command_mkdir(argument);
            } else {
                command_cat(argument);
            }
        } else if (!resolve_path(argument, current_directory, path)) {
            user_print("Invalid path\n");
        } else if (string_equal(cmd, "ls")) {
            command_ls(path);
        } else if (string_equal(cmd, "mkdir")) {
            command_mkdir(path);
        } else {
            command_cat(path);
        }
    }
    else {
        user_print("Unknown command: ");
        user_print(cmd);
        user_write('\n');
    }
}
