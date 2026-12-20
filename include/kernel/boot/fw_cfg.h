#pragma once

/* Returns the file size, zero if absent, or -1 for an unsupported item. */
int fw_cfg_read_file(const char* name, void* buffer, unsigned int capacity);
