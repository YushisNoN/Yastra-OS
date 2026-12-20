#include "syscall.h"

void _start(void) {
    unsigned int pid = (unsigned int)user_getpid();
#ifdef YASTRA_WORKER
    user_print("worker ");
    user_print_uint(pid);
    user_print(" start\n");

    volatile unsigned int work = pid;
    unsigned int started = user_uptime();
    do {
        for (unsigned int i = 0; i < 100000U; i++) {
            work += i;
        }
    } while (user_uptime() - started < 5);

    user_print("worker ");
    user_print_uint(pid);
    user_print(" done\n");
#else
    user_print("demo: PID ");
    user_print_uint(pid);
    user_print(" ran in user mode\n");
#endif
    user_exit();
}
