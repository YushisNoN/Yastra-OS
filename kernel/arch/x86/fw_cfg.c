#include "kernel/boot/fw_cfg.h"

#define FW_CFG_SELECTOR_PORT 0x510
#define FW_CFG_DATA_PORT     0x511
#define FW_CFG_SIGNATURE     0x0000
#define FW_CFG_FILE_DIR      0x0019
#define FW_CFG_FILE_FIRST    0x0020
#define FW_CFG_FILE_LIMIT    0x4000
#define FW_CFG_WRITE_BIT     0x4000
#define FW_CFG_NAME_SIZE     56

static void select_item(unsigned short key) {
    __asm__ volatile("outw %0, %w1" :: "a"(key), "Nd"(FW_CFG_SELECTOR_PORT));
}

static unsigned char read_byte(void) {
    unsigned char value;
    __asm__ volatile("inb %w1, %0" : "=a"(value) : "Nd"(FW_CFG_DATA_PORT));
    return value;
}

static unsigned int read_big_endian(unsigned int width) {
    unsigned int value = 0;
    for (unsigned int i = 0; i < width; i++) {
        value = (value << 8) | read_byte();
    }
    return value;
}

static int names_equal(const char* left, const char* right) {
    while (*left && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}

int fw_cfg_read_file(const char* name, void* buffer, unsigned int capacity) {
    select_item(FW_CFG_SIGNATURE);
    if (read_big_endian(4) != 0x51454D55) {  /* QEMU */
        return 0;
    }

    select_item(FW_CFG_FILE_DIR);
    unsigned int count = read_big_endian(4);
    if (count > FW_CFG_FILE_LIMIT) {
        return -1;
    }
    for (unsigned int i = 0; i < count; i++) {
        unsigned int size = read_big_endian(4);
        unsigned int key = read_big_endian(2);
        read_big_endian(2);  /* Reserved. */
        char entry_name[FW_CFG_NAME_SIZE + 1];
        for (unsigned int j = 0; j < FW_CFG_NAME_SIZE; j++) {
            entry_name[j] = (char)read_byte();
        }
        entry_name[FW_CFG_NAME_SIZE] = '\0';
        if (!names_equal(entry_name, name)) {
            continue;
        }
        if (!size || size > capacity || size > 0x7FFFFFFFU ||
            key < FW_CFG_FILE_FIRST || (key & FW_CFG_WRITE_BIT)) {
            return -1;
        }

        select_item((unsigned short)key);
        unsigned char* bytes = buffer;
        for (unsigned int j = 0; j < size; j++) {
            bytes[j] = read_byte();
        }
        return (int)size;
    }
    return 0;
}
