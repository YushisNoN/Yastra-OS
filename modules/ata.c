#include "kernel/block.h"

#define ATA_DATA         0x1F0
#define ATA_SECTOR_COUNT 0x1F2
#define ATA_LBA_LOW      0x1F3
#define ATA_LBA_MID      0x1F4
#define ATA_LBA_HIGH     0x1F5
#define ATA_DEVICE       0x1F6
#define ATA_COMMAND      0x1F7
#define ATA_ALT_STATUS   0x3F6
#define ATA_CONTROL      0x3F6

#define ATA_BUSY         0x80
#define ATA_ERROR        0x21
#define ATA_DRQ          0x08
#define ATA_POLL_LIMIT   200000U
#define ATA_LBA28_LIMIT  0x10000000U

/* Primary slave is the data disk. The primary master contains the boot image. */
static block_driver_t driver;

static void out_byte(unsigned short port, unsigned char value) {
    __asm__ volatile("outb %0, %1" :: "a"(value), "Nd"(port));
}

static unsigned char in_byte(unsigned short port) {
    unsigned char value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static unsigned short read_word(void) {
    unsigned short value;
    __asm__ volatile("inw %w1, %0" : "=a"(value) : "Nd"(ATA_DATA));
    return value;
}

static void bus_delay(void) {
    for (unsigned int i = 0; i < 4; i++) {
        in_byte(ATA_ALT_STATUS);
    }
}

static int wait_for_idle(void) {
    for (unsigned int i = 0; i < ATA_POLL_LIMIT; i++) {
        unsigned char status = in_byte(ATA_ALT_STATUS);
        if (status == 0 || status == 0xFF) {
            return -1;
        }
        if (!(status & (ATA_BUSY | ATA_DRQ))) {
            return 0;
        }
    }
    return -1;
}

static int wait_for_data(void) {
    bus_delay();
    for (unsigned int i = 0; i < ATA_POLL_LIMIT; i++) {
        unsigned char status = in_byte(ATA_ALT_STATUS);
        if (status == 0 || status == 0xFF) {
            return -1;
        }
        if (!(status & ATA_BUSY)) {
            if (status & ATA_ERROR) {
                return -1;
            }
            if (status & ATA_DRQ) {
                return 0;
            }
        }
    }
    return -1;
}

static int ata_read_sector(unsigned int lba, void* buffer) {
    if (lba >= driver.sectors) {
        return -1;
    }
    out_byte(ATA_DEVICE, 0xF0 | (unsigned char)(lba >> 24));
    bus_delay();
    if (wait_for_idle() != 0) {
        return -1;
    }
    out_byte(ATA_SECTOR_COUNT, 1);
    out_byte(ATA_LBA_LOW, (unsigned char)lba);
    out_byte(ATA_LBA_MID, (unsigned char)(lba >> 8));
    out_byte(ATA_LBA_HIGH, (unsigned char)(lba >> 16));
    out_byte(ATA_COMMAND, 0x20);  /* READ SECTORS */
    if (wait_for_data() != 0) {
        return -1;
    }
    unsigned char* bytes = buffer;
    for (unsigned int i = 0; i < BLOCK_SECTOR_SIZE; i += 2) {
        unsigned short word = read_word();
        bytes[i] = (unsigned char)word;
        bytes[i + 1] = (unsigned char)(word >> 8);
    }
    return 0;
}

int module_init(void) {
    out_byte(ATA_CONTROL, 0x02);  /* Poll instead of enabling ATA IRQs. */
    out_byte(ATA_DEVICE, 0xB0);
    bus_delay();
    if (wait_for_idle() != 0) {
        return -1;
    }
    out_byte(ATA_SECTOR_COUNT, 0);
    out_byte(ATA_LBA_LOW, 0);
    out_byte(ATA_LBA_MID, 0);
    out_byte(ATA_LBA_HIGH, 0);
    out_byte(ATA_COMMAND, 0xEC);  /* IDENTIFY DEVICE */
    if (wait_for_data() != 0) {
        return -1;
    }

    unsigned short identity[256];
    for (unsigned int i = 0; i < 256; i++) {
        identity[i] = read_word();
    }
    if (!(identity[49] & (1U << 9)) || (identity[106] & 0xD000U) == 0x5000U) {
        return -1;
    }
    unsigned int sectors = identity[60] | ((unsigned int)identity[61] << 16);
    driver = (block_driver_t){
        .abi_version = BLOCK_ABI_VERSION,
        .sectors = sectors < ATA_LBA28_LIMIT ? sectors : ATA_LBA28_LIMIT,
        .read_sector = ata_read_sector,
    };
    return block_register(&driver);
}

int module_deinit(void) {
    return block_unregister(&driver);
}
