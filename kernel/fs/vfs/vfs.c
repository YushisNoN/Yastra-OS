#include "kernel/fs/vfs.h"
#include "structs.h"

int vfs_read(vfs_node_t* node, unsigned int offset, void* buffer, unsigned int size) {
    if (!node || !node->operations || !node->operations->read) {
        return -1;
    }

    return node->operations->read(node, offset, buffer, size);
}

int vfs_write(vfs_node_t* node, unsigned int offset, const void* buffer, unsigned int size) {
    if (!node || node->read_only || !node->operations || !node->operations->write) {
        return -1;
    }

    return node->operations->write(node, offset, buffer, size);
}

vfs_node_t* vfs_lookup(vfs_node_t* directory, const char* name) {
    if(!directory || !name) {
        return NULL;
    }

    if(directory->type != VFS_NODE_DIRECTORY) {
        return NULL;
    }

    if(!directory->operations || !directory->operations->lookup) {
        return NULL;
    }

    vfs_node_t* child = directory->operations->lookup(directory, name);
    return child && child->mounted_root ? child->mounted_root : child;
}

static vfs_node_t* walk_path(vfs_node_t* root, const char* path, unsigned int create_type) {
    if(!root || !path) {
        return NULL;
    }

    vfs_node_t* current = root;
    while(*path == '/') {
        path++;
    }
    if(*path == '\0') {
        return create_type ? NULL : root;
    }
    
    char component[FS_NAME_MAX];
    while(*path) {
        unsigned int length = 0;
        while(*path && *path != '/') {
            if(length >= sizeof(component) - 1) {
                return NULL;
            }
            component[length++] = *path++;
        }
        component[length] = '\0';
        int trailing_slash = *path == '/';
        while(*path == '/') {
            path++;
        }
        if(current->type != VFS_NODE_DIRECTORY) {
            return NULL;
        }

        if (create_type && !*path) {
            if ((create_type == VFS_NODE_FILE && trailing_slash) ||
                current->read_only || !current->operations || !current->operations->create) {
                return NULL;
            }
            return current->operations->create(current, component, create_type);
        }

        if (component[0] == '.' && component[1] == '\0') {
            continue;
        }

        current = vfs_lookup(current, component);

        if (!current) {
            return NULL;
        }
        if (trailing_slash && !*path && current->type != VFS_NODE_DIRECTORY) {
            return NULL;
        }
    }
    return current;
}

vfs_node_t* vfs_lookup_path(vfs_node_t* root, const char* path) {
    return walk_path(root, path, 0);
}

vfs_node_t* vfs_create_path(vfs_node_t* root, const char* path, unsigned int type) {
    if (type != VFS_NODE_FILE && type != VFS_NODE_DIRECTORY) {
        return NULL;
    }
    return walk_path(root, path, type);
}

int vfs_readdir(vfs_node_t* directory, unsigned int index, fs_dirent_t* entry) {
    if (!directory || directory->type != VFS_NODE_DIRECTORY || !entry ||
        !directory->operations || !directory->operations->readdir) {
        return -1;
    }
    return directory->operations->readdir(directory, index, entry);
}

int vfs_truncate(vfs_node_t* node) {
    if (!node || node->type != VFS_NODE_FILE || node->read_only || !node->operations ||
        !node->operations->truncate) {
        return -1;
    }
    return node->operations->truncate(node);
}
