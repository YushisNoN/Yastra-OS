#pragma once

#ifndef RAMFS_H
#define RAMFS_H

#include "kernel/fs/vfs.h"

int ramfs_init(void);
vfs_node_t* ramfs_root(void);
vfs_node_t* ramfs_create_file(vfs_node_t* parent, const char* name);
vfs_node_t* ramfs_create_directory(vfs_node_t* parent, const char* name);
vfs_node_t* ramfs_lookup(vfs_node_t* directory, const char* name);

#endif