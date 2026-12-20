#pragma once

#define SYS_EXIT        1
#define SYS_WRITE       2
#define SYS_READ        3
#define SYS_CLEAR       4
#define SYS_UPTIME      5
#define SYS_OPEN        6
#define SYS_FILE_READ   7
#define SYS_FILE_WRITE  8
#define SYS_CLOSE       9
#define SYS_READDIR     10
#define SYS_MKDIR       11
#define SYS_MODULE      12
#define SYS_SPAWN       13
#define SYS_WAIT        14
#define SYS_GETPID      15
#define SYS_CONSOLE     16
#define SYS_SCHEDULER   17
#define SYS_PROCESS_INFO 18
#define SYS_STORAGE     19

#define PROCESS_STATUS_PAGE_FAULT 139
#define PROCESS_STATUS_DIVIDE_ERROR 136
#define PROCESS_STATUS_INVALID_OPCODE 132
#define PROCESS_STATUS_GENERAL_PROTECTION 139
#define PROCESS_NAME_MAX 20

#define SCHEDULER_QUERY 0U
#define SCHEDULER_ROUND_ROBIN 1U
#define SCHEDULER_YASTRA 2U

typedef enum {
    PROCESS_READY,
    PROCESS_RUNNING,
    PROCESS_BLOCKED,
    PROCESS_TERMINATED,
} process_state_t;

typedef struct {
    unsigned int pid;
    unsigned int parent_pid;
    unsigned int state;
    unsigned int cpu_ticks;
    unsigned int rr_dispatches;
    unsigned int yastra_dispatches;
    char name[PROCESS_NAME_MAX];
} process_info_t;

#define MODULE_LOAD       1
#define MODULE_UNLOAD     2
#define MODULE_AVAILABLE_INFO 3
#define MODULE_ACTIVE_INFO    4

#define MODULE_NAME_MAX 16
#define MODULE_PATH_MAX 40
#define MODULE_HELP_MAX 192

typedef struct {
    unsigned int id;
    unsigned int version;
    char name[MODULE_NAME_MAX];
    char path[MODULE_PATH_MAX];
    char help[MODULE_HELP_MAX];
} module_info_t;

#define STORAGE_MOUNT   1
#define STORAGE_UNMOUNT 2

#define CONSOLE_QUERY     0
#define CONSOLE_VGA       1
#define CONSOLE_SERIAL    2

#define MODULE_OK              0
#define MODULE_UNAVAILABLE    -1
#define MODULE_BUSY           -2
#define MODULE_INVALID_IMAGE  -3
#define MODULE_ALREADY_LOADED -4

#define FS_OPEN_READ     1U
#define FS_OPEN_WRITE    2U
#define FS_OPEN_CREATE   4U
#define FS_OPEN_TRUNCATE 8U

#define FS_NAME_MAX 128
#define FS_PATH_MAX 256
#define FS_ENTRY_FILE 1U
#define FS_ENTRY_DIRECTORY 2U

typedef struct {
    unsigned int type;
    char name[FS_NAME_MAX];
} fs_dirent_t;
