#include "kernel/process/scheduler.h"
#include "structs.h"
#define SCHEDULER_QUANTUM   5


static process_t* process_queue = NULL;
static unsigned int quantum_counter = 0;
static process_t* idle_process = NULL;


void scheduler_init(void) {
    process_queue = NULL;
    current_process = NULL;
}



void scheduler_add(process_t* process) {
    if(!process) {
        return;
    }

    process->next = NULL;
    if(!process_queue) {
        process_queue = process;
        process->next = process;
        return;
    }

    process_t* tail = process_queue;
    while(tail->next != process_queue) {
        tail = tail->next;
    }
    tail->next = process;
    process->next = process_queue;
}

process_t* scheduler_next(void) {
    if (!process_queue) {
        return idle_process;
    }

    process_t* start = process_queue;

    if (current_process && current_process != idle_process) {
        process_t* p = process_queue;

        do {
            if (p == current_process) {
                start = p->next;
                break;
            }

            p = p->next;
        } while (p != process_queue);
    }

    process_t* candidate = start;

    do {
        if (candidate->state == PROCESS_READY || candidate->state == PROCESS_RUNNING) {
            return candidate;
        }

        candidate = candidate->next;
    } while (candidate != start);

    return idle_process;
}

void scheduler_tick(void) {

    process_reap_terminated();

    if(!current_process) {
        return;
    }

    quantum_counter++;
    if(quantum_counter < SCHEDULER_QUANTUM) {
        return;
    }
    quantum_counter = 0;
    process_t* next = scheduler_next();

    if(next && next != current_process) {
        process_switch_to(next);
    }
}

process_t* scheduler_remove(process_t* process) {
    if(!process_queue || !process) {
        return NULL;
    }

    process_t* prev = process_queue;
    while(prev->next != process) {
        prev = prev->next;

        if(prev == process_queue) {
            return NULL;
        }
    }

    process_t* next = process->next;
    if(next == process) {
        process_queue = NULL;
        next = NULL;
    }
    else {
        prev->next = next;
        if(process_queue == process) {
            process_queue = next;
        }
    }
    process->next = NULL;
    return next;
}

void scheduler_block_current(void) {
    if(!current_process) {
        return;
    }

    current_process->state = PROCESS_BLOCKED;
    process_t* next = scheduler_next();

    if(next) {
        process_switch_to(next);
    }
}

void scheduler_unblock(process_t *process) {
    if(!process) {
        return;
    }

    if(process->state == PROCESS_BLOCKED) {
        process->state = PROCESS_READY;
    }
}

void scheduler_set_idle(process_t* process) {
    idle_process = process;
}
