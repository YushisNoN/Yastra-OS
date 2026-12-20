#pragma once

#ifndef VFS_H
#define VFS_H

#include "uapi/syscall.h"

typedef struct vfs_node         vfs_node_t;
typedef struct vfs_operations   vfs_operations_t;

#define VFS_NODE_FILE           FS_ENTRY_FILE
#define VFS_NODE_DIRECTORY      FS_ENTRY_DIRECTORY

struct vfs_operations {
    int (*read)(
        vfs_node_t* node,
        unsigned int offset,
        void* buffer,
        unsigned int size
    );

    int (*write)(
        vfs_node_t* node,
        unsigned int offset,
        const void* buffer,
        unsigned int size
    );
    vfs_node_t* (*lookup)(
        vfs_node_t* directory,
        const char* name
    );
    vfs_node_t* (*create)(vfs_node_t* directory, const char* name, unsigned int type);
    int (*readdir)(vfs_node_t* directory, unsigned int index, fs_dirent_t* entry);
    int (*truncate)(vfs_node_t* node);
};

struct vfs_node {
    const char* name;
    unsigned int type;
    unsigned int size;
    int read_only;
    unsigned int open_count;
    vfs_node_t* mounted_root;

    void* private_data;

    vfs_operations_t* operations;
};

int vfs_read(vfs_node_t* node, unsigned int offset, void* buffer, unsigned int size);

int vfs_write(vfs_node_t* node, unsigned int offset, const void* buffer, unsigned int size);

vfs_node_t* vfs_lookup(vfs_node_t* directory, const char* name);
vfs_node_t* vfs_lookup_path(vfs_node_t* root, const char* path);
vfs_node_t* vfs_create_path(vfs_node_t* root, const char* path, unsigned int type);
int vfs_readdir(vfs_node_t* directory, unsigned int index, fs_dirent_t* entry);
int vfs_truncate(vfs_node_t* node);

#endif
