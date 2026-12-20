#pragma once

#define BLOCK_ABI_VERSION 1U
#define BLOCK_SECTOR_SIZE 512U

typedef struct {
    unsigned int abi_version;
    unsigned int sectors;
    int (*read_sector)(unsigned int lba, void* buffer);
} block_driver_t;

int block_register(const block_driver_t* driver);
int block_unregister(const block_driver_t* driver);
const block_driver_t* block_acquire(void);
void block_release(void);
