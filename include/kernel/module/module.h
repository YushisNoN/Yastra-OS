#pragma once

#include "kernel/fs/vfs.h"

void module_import_available(void);
int module_load_available(const char* identifier);
int module_unload_available(const char* name);
int module_get_info(unsigned int operation, unsigned int index, module_info_t* info);
