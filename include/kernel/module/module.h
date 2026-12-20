#pragma once

#include "kernel/fs/vfs.h"

void module_import_serial(void);
int module_load_serial(vfs_node_t* source);
int module_unload_serial(void);
