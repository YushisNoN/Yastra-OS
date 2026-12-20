#pragma once

#ifndef COMMANDS_H
#define COMMANDS_H
int string_equal(const char* a, const char* b);

void command_help(void);
void command_about(void);
void command_clear(void);
void command_uptime(void);
void command_version(void);
void command_exit(void);
void command_ls(const char* path);
void command_mkdir(const char* path);
void command_cat(const char* path);
void command_write(const char* path, const char* text);
void command_module(const char* action, const char* path);
void command_console(const char* output);
void command_run(const char* first, const char* second);

#endif
