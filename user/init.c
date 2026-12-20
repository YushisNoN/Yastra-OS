#include "include/syscall.h"
#include "shell.h"

#define INPUT_BUFFER_SIZE       128

void _start(void) {
    char input[INPUT_BUFFER_SIZE];
    char current_directory[FS_PATH_MAX];
    current_directory[0] = '/';
    current_directory[1] = '\0';
    unsigned int index = 0;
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
