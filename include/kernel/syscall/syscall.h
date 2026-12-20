#pragma once

#ifndef SYSCALL_H
#define SYSCALL_H

#include "uapi/syscall.h"


void syscall_wake_reader(void);
int syscall_reader_waiting(void);

#endif
