#pragma once
#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "process.h"

void scheduler_init(void);
void scheduler_add(process_t *process);
process_t* scheduler_next(void);
void scheduler_tick(void);
process_t* scheduler_remove(process_t* process);


void scheduler_block_current(void);
void scheduler_unblock(process_t* process);
void scheduler_set_idle(process_t* process);
void scheduler_note_switch(process_t* previous, process_t* next);
int scheduler_policy(unsigned int requested);

#endif
