#include "include/syscall.h"
#include "shell.h"

#define INPUT_BUFFER_SIZE       128

static void start_console(void) {
    int ata = user_module(MODULE_LOAD, "ata");
    int serial = user_module(MODULE_LOAD, "serial");
    if ((serial == MODULE_OK || serial == MODULE_ALREADY_LOADED) &&
        user_console(CONSOLE_SERIAL) == 0) {
        user_print("Console: COM1\n");
    } else {
        user_print("Console: VGA (serial unavailable)\n");
    }
    if (ata != MODULE_OK && ata != MODULE_ALREADY_LOADED) {
        user_print("ATA module unavailable\n");
    }
}

void _start(void) {
    char input[INPUT_BUFFER_SIZE];
    char current_directory[FS_PATH_MAX];
    current_directory[0] = '/';
    current_directory[1] = '\0';
    unsigned int index = 0;
    start_console();
    shell_prompt(current_directory);
    while(1) {
        int c = user_read();
        if(c < 0) {
            continue;
        }

        if(c == '\b') {
            if(index > 0) {
                index--;
                user_write('\b');
                user_write(' ');
                user_write('\b');
            }
            continue;
        }

        if(c == '\n') {
            user_write('\n');
            input[index] = '\0';
            shell_execute(input, current_directory);
            
            index = 0;
            shell_prompt(current_directory);
            continue;
        }

        if(index < INPUT_BUFFER_SIZE - 1) {
            input[index++] = (char)c;
            user_write((char)c);
        }
    }
}
