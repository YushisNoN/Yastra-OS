#include <stdio.h>
#include <stdlib.h>


#include "kernel/fs/vfs.h"
#include "kernel/fs/ramfs.h"

static int test_strcmp(const char* a, const char* b) {
    while (*a && *b && *a == *b) {
        a++;
        b++;
    }

    return (unsigned char)*a - (unsigned char)*b;
}

static int test_memcmp(
    const void* a,
    const void* b,
    size_t size
) {
    const unsigned char* first = a;
    const unsigned char* second = b;

    for (size_t i = 0; i < size; i++) {
        if (first[i] != second[i]) {
            return first[i] - second[i];
        }
    }

    return 0;
}

static void test_memset(void* ptr, int value, size_t size) {
    unsigned char* bytes = ptr;

    for (size_t i = 0; i < size; i++) {
        bytes[i] = (unsigned char)value;
    }
}

/* Host versions of kernel heap functions */

void* kmalloc(size_t size) {
    return malloc(size);
}

void kfree(void* ptr) {
    free(ptr);
}

static int failures = 0;

#define CHECK(condition)                                      \
    do {                                                      \
        if (!(condition)) {                                   \
            printf("FAIL: %s:%d: %s\n",                       \
                   __FILE__, __LINE__, #condition);             \
            failures++;                                       \
        } else {                                               \
            printf("PASS: %s\n", #condition);                 \
        }                                                      \
    } while (0)

int main(void) {
    CHECK(ramfs_init() == 0);

    vfs_node_t* root = ramfs_root();

    CHECK(root != NULL);
    CHECK(root->type == VFS_NODE_DIRECTORY);

    vfs_node_t* etc = ramfs_create_directory(root, "etc");
    CHECK(etc != NULL);

    vfs_node_t* config = ramfs_create_file(etc, "config");
    CHECK(config != NULL);
    CHECK(config->type == VFS_NODE_FILE);

    CHECK(vfs_lookup(root, "etc") == etc);
    CHECK(vfs_lookup(etc, "config") == config);

    CHECK(vfs_lookup_path(root, "/etc/config") == config);
    CHECK(vfs_lookup_path(root, "///etc///config") == config);
    CHECK(vfs_lookup_path(root, "/etc/./config") == config);
    CHECK(vfs_lookup_path(root, "/") == root);
    CHECK(vfs_lookup_path(root, "") == root);

    CHECK(vfs_lookup(root, "missing") == NULL);
    CHECK(vfs_lookup(config, "anything") == NULL);
    CHECK(vfs_lookup_path(root, "/missing/file") == NULL);

    const char message[] = "MyOS VFS test";
    char buffer[64] = {0};

    int written = vfs_write(
        config,
        0,
        message,
        sizeof(message)
    );

    CHECK(written == (int)sizeof(message));
    CHECK(config->size == sizeof(message));

    int read = vfs_read(
        config,
        0,
        buffer,
        sizeof(buffer)
    );

    CHECK(read == (int)sizeof(message));
    CHECK(test_strcmp(buffer, message) == 0);

    test_memset(buffer, 0, sizeof(buffer));

    read = vfs_read(config, 5, buffer, 4);

    CHECK(read == 4);
    CHECK(test_memcmp(buffer, message + 5, 4) == 0);

    CHECK(vfs_read(NULL, 0, buffer, sizeof(buffer)) == -1);
    CHECK(vfs_write(NULL, 0, message, sizeof(message)) == -1);

    CHECK(vfs_write(root, 0, message, sizeof(message)) == -1);

    /* Test buffer growth */

    char large_data[256];
    char large_result[256];

    for (unsigned int i = 0; i < sizeof(large_data); i++) {
        large_data[i] = (char)(i & 0x7F);
    }

    vfs_node_t* large_file = ramfs_create_file(root, "large");
    CHECK(large_file != NULL);

    written = vfs_write(
        large_file,
        0,
        large_data,
        sizeof(large_data)
    );

    CHECK(written == (int)sizeof(large_data));

    test_memset(large_result, 0, sizeof(large_result));

    read = vfs_read(
        large_file,
        0,
        large_result,
        sizeof(large_result)
    );

    CHECK(read == (int)sizeof(large_result));
    CHECK(test_memcmp(large_data, large_result, sizeof(large_data)) == 0);

    /* Duplicate names must be rejected */

    CHECK(ramfs_create_file(root, "large") == NULL);
    CHECK(ramfs_create_directory(root, "etc") == NULL);

    /* Directory iteration and creation through VFS. */

    vfs_node_t* docs = vfs_create_path(root, "/docs/", VFS_NODE_DIRECTORY);
    CHECK(docs != NULL);
    fs_dirent_t entry;
    CHECK(vfs_readdir(docs, 0, &entry) == 0);

    vfs_node_t* note = vfs_create_path(root, "/docs/./note", VFS_NODE_FILE);
    CHECK(note != NULL);
    CHECK(vfs_lookup_path(root, "/docs/note") == note);
    CHECK(vfs_lookup_path(root, "/docs/note/") == NULL);
    CHECK(vfs_create_path(root, "/docs/note", VFS_NODE_FILE) == NULL);
    CHECK(vfs_create_path(root, "/docs/.", VFS_NODE_FILE) == NULL);
    CHECK(vfs_create_path(root, "/missing/note", VFS_NODE_FILE) == NULL);
    CHECK(vfs_readdir(note, 0, &entry) == -1);
    CHECK(vfs_readdir(docs, 0, &entry) == 1);
    CHECK(entry.type == FS_ENTRY_FILE && test_strcmp(entry.name, "note") == 0);
    CHECK(vfs_create_path(root, "/docs/sub", VFS_NODE_DIRECTORY) != NULL);
    CHECK(vfs_readdir(docs, 1, &entry) == 1);
    CHECK(entry.type == FS_ENTRY_DIRECTORY && test_strcmp(entry.name, "sub") == 0);
    CHECK(vfs_readdir(docs, 2, &entry) == 0);

    /* Truncation, empty writes and holes left by a write at an old offset. */

    CHECK(vfs_write(note, 0, "before", 6) == 6);
    CHECK(vfs_truncate(docs) == -1);
    CHECK(vfs_truncate(note) == 0);
    CHECK(vfs_read(note, 0, buffer, sizeof(buffer)) == 0);
    CHECK(vfs_write(note, 10, "", 0) == 0);
    CHECK(note->size == 0);
    CHECK(vfs_write(note, 3, "x", 1) == 1);
    CHECK(vfs_read(note, 0, buffer, sizeof(buffer)) == 4);
    CHECK(test_memcmp(buffer, "\0\0\0x", 4) == 0);

    note->read_only = 1;
    CHECK(vfs_write(note, 0, "changed", 7) == -1);
    CHECK(vfs_truncate(note) == -1);
    CHECK(vfs_read(note, 0, buffer, sizeof(buffer)) == 4);
    CHECK(test_memcmp(buffer, "\0\0\0x", 4) == 0);

    if (failures) {
        printf("\n%d test(s) failed\n", failures);
        return 1;
    }

    printf("\nAll filesystem tests passed\n");
    return 0;
}
