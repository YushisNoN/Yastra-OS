#pragma once

#include "kernel/fs/vfs.h"

void module_import_demo(void);
int hello_module_load(vfs_node_t* source);
int hello_module_unload(void);
int module_acquire(int* handle);
int module_release(int* handle);
int module_call(int handle);
