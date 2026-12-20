#include "kernel/fs/disk.h"
#include "kernel/block.h"
#include "kernel/fs/ramfs.h"
#include "string.h"
#include <stddef.h>

#define DISK_FILE_LIMIT 32U
#define DISK_READ_LIMIT (32U * 1024U)
#define TAR_NAME_SIZE 100U
#define TAR_SIZE 124U
#define TAR_CHECKSUM 148U
#define TAR_TYPE 156U
#define TAR_MAGIC 257U
#define TAR_PREFIX 345U

typedef struct {
    vfs_node_t node;
    unsigned int first_sector;
    char name[TAR_NAME_SIZE + 1];
} disk_file_t;

static disk_file_t files[DISK_FILE_LIMIT];
static unsigned int file_count;
static const block_driver_t* device;
static vfs_node_t* mount_point;

static vfs_node_t* disk_lookup(vfs_node_t* directory, const char* name) {
    (void)directory;
    for (unsigned int i = 0; i < file_count; i++) {
        const char* stored = files[i].name;
        const char* query = name;
        while (*stored && *stored == *query) {
            stored++;
            query++;
        }
        if (*stored == *query) {
            return &files[i].node;
        }
    }
    return NULL;
}

static int disk_readdir(vfs_node_t* directory, unsigned int index, fs_dirent_t* entry) {
    (void)directory;
    if (index >= file_count) {
        return 0;
    }
    *entry = (fs_dirent_t){ .type = FS_ENTRY_FILE };
    memcpy(entry->name, files[index].name, sizeof(files[index].name));
    return 1;
}

static int disk_read(vfs_node_t* node, unsigned int offset, void* buffer, unsigned int size) {
    if (offset >= node->size) {
        return 0;
    }
    if (size > node->size - offset) {
        size = node->size - offset;
    }
    if (size > DISK_READ_LIMIT) {
        size = DISK_READ_LIMIT;
    }

    const disk_file_t* file = node->private_data;
    unsigned char sector[BLOCK_SECTOR_SIZE];
    unsigned int copied = 0;
    while (copied < size) {
        unsigned int position = offset + copied;
        unsigned int in_sector = position % BLOCK_SECTOR_SIZE;
        if (device->read_sector(file->first_sector + position / BLOCK_SECTOR_SIZE, sector) != 0) {
            return copied ? (int)copied : -1;
        }
        unsigned int count = BLOCK_SECTOR_SIZE - in_sector;
        if (count > size - copied) {
            count = size - copied;
        }
        memcpy((unsigned char*)buffer + copied, sector + in_sector, count);
        copied += count;
    }
    return (int)copied;
}

static vfs_operations_t file_ops = { .read = disk_read };
static vfs_operations_t directory_ops = { .lookup = disk_lookup, .readdir = disk_readdir };
static vfs_node_t disk_root = {
    .name = "disk", .type = VFS_NODE_DIRECTORY, .read_only = 1, .operations = &directory_ops,
};

static int read_octal(const unsigned char* text, unsigned int length, unsigned int* result) {
    unsigned int i = 0;
    while (i < length && text[i] == ' ') {
        i++;
    }
    unsigned int start = i;
    unsigned int value = 0;
    while (i < length && text[i] >= '0' && text[i] <= '7') {
        if (value > 0xFFFFFFFFU / 8U) {
            return 0;
        }
        value = value * 8U + (unsigned int)(text[i++] - '0');
    }
    if (i == start) {
        return 0;
    }
    while (i < length) {
        if (text[i] != 0 && text[i] != ' ') {
            return 0;
        }
        i++;
    }
    *result = value;
    return 1;
}

static int zero_sector(const unsigned char* sector) {
    for (unsigned int i = 0; i < BLOCK_SECTOR_SIZE; i++) {
        if (sector[i]) {
            return 0;
        }
    }
    return 1;
}

static int valid_header(const unsigned char* sector, unsigned int* size) {
    static const char magic[] = "ustar";
    for (unsigned int i = 0; i < sizeof(magic); i++) {
        if (sector[TAR_MAGIC + i] != (unsigned char)magic[i]) {
            return 0;
        }
    }
    if (sector[TAR_PREFIX] || (sector[TAR_TYPE] != '0' && sector[TAR_TYPE] != 0)) {
        return 0;
    }
    unsigned int expected;
    if (!read_octal(sector + TAR_CHECKSUM, 8, &expected) || !read_octal(sector + TAR_SIZE, 12, size)) {
        return 0;
    }
    unsigned int actual = 0;
    for (unsigned int i = 0; i < BLOCK_SECTOR_SIZE; i++) {
        actual += i >= TAR_CHECKSUM && i < TAR_CHECKSUM + 8 ? ' ' : sector[i];
    }
    return actual == expected;
}

static int index_archive(void) {
    unsigned char header[BLOCK_SECTOR_SIZE];
    unsigned int lba = 0;
    file_count = 0;
    while (lba < device->sectors) {
        if (device->read_sector(lba, header) != 0) {
            return 0;
        }
        if (zero_sector(header)) {
            return lba + 1 < device->sectors &&
                   device->read_sector(lba + 1, header) == 0 && zero_sector(header);
        }
        unsigned int size;
        if (file_count == DISK_FILE_LIMIT || !valid_header(header, &size)) {
            return 0;
        }
        unsigned int data_sectors = size / BLOCK_SECTOR_SIZE + (size % BLOCK_SECTOR_SIZE != 0);
        if (data_sectors >= device->sectors - lba) {
            return 0;
        }

        disk_file_t* file = &files[file_count];
        unsigned int length = 0;
        while (length < TAR_NAME_SIZE && header[length]) {
            unsigned char ch = header[length];
            if (ch < '!' || ch > '~' || ch == '/') {
                return 0;
            }
            file->name[length++] = (char)ch;
        }
        memset(file->name + length, 0, sizeof(file->name) - length);
        if (!length || (file->name[0] == '.' &&
            (length == 1 || (length == 2 && file->name[1] == '.'))) || disk_lookup(NULL, file->name)) {
            return 0;
        }
        file->first_sector = lba + 1;
        file->node = (vfs_node_t){
            .name = file->name, .type = VFS_NODE_FILE, .size = size, .read_only = 1,
            .private_data = file, .operations = &file_ops,
        };
        file_count++;
        lba += 1 + data_sectors;
    }
    return 0;
}

int disk_mount(void) {
    if (device || (!mount_point && vfs_lookup(ramfs_root(), "disk"))) {
        return MODULE_BUSY;
    }
    device = block_acquire();
    if (!device) {
        return MODULE_UNAVAILABLE;
    }
    int result = MODULE_INVALID_IMAGE;
    if (index_archive()) {
        if (!mount_point) {
            mount_point = ramfs_create_directory(ramfs_root(), "disk");
        }
        if (mount_point) {
            mount_point->read_only = 1;
            mount_point->mounted_root = &disk_root;
            return MODULE_OK;
        }
        result = MODULE_UNAVAILABLE;
    }
    block_release();
    device = NULL;
    file_count = 0;
    return result;
}

int disk_unmount(void) {
    if (!device) {
        return MODULE_UNAVAILABLE;
    }
    if (disk_root.open_count) {
        return MODULE_BUSY;
    }
    for (unsigned int i = 0; i < file_count; i++) {
        if (files[i].node.open_count) {
            return MODULE_BUSY;
        }
    }

    mount_point->mounted_root = NULL;
    file_count = 0;
    device = NULL;
    block_release();
    return MODULE_OK;
}
