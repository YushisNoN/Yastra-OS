#include "kernel/process/scheduler.h"
#include "kernel/process/yastra.h"
#include "kernel/pit.h"
#include "structs.h"
#define SCHEDULER_QUANTUM 5U
#define YASTRA_MAX_WAIT_TICKS 100U


static process_t* process_queue = NULL;
static unsigned int quantum_counter = 0;
static process_t* idle_process = NULL;
static unsigned int policy = SCHEDULER_ROUND_ROBIN;


void scheduler_init(void) {
    process_queue = NULL;
    current_process = NULL;
    quantum_counter = 0;
    policy = SCHEDULER_ROUND_ROBIN;
}

int scheduler_policy(unsigned int requested) {
    if (requested == SCHEDULER_ROUND_ROBIN || requested == SCHEDULER_YASTRA) {
        policy = requested;
    } else if (requested != SCHEDULER_QUERY) {
        return -1;
    }
    return (int)policy;
}

void scheduler_add(process_t* process) {
    if(!process) {
        return;
    }

    process->ready_since = pit_get_ticks();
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
    process_t* selected = NULL;
    int best_score = -1;
    unsigned int longest_wait = 0;
    unsigned int now = pit_get_ticks();

    do {
        if (candidate->state == PROCESS_READY || candidate->state == PROCESS_RUNNING) {
            if (policy == SCHEDULER_ROUND_ROBIN) {
                return candidate;
            }

            int ready = candidate->state == PROCESS_READY;
            unsigned int wait = ready ? now - candidate->ready_since : 0;
            if (wait >= YASTRA_MAX_WAIT_TICKS) {
                // Prefer the longest-waiting task once it reaches the age limit.
                if (wait > longest_wait) {
                    longest_wait = wait;
                    selected = candidate;
                }
            } else if (!longest_wait) {
                unsigned int recent_cpu = ready ? candidate->last_slice_ticks : quantum_counter;
                int score = yastra_score(wait, recent_cpu, candidate->woke_from_block);
                if (score > best_score) {
                    best_score = score;
                    selected = candidate;
                }
            }
        }

        candidate = candidate->next;
    } while (candidate != start);

    return selected ? selected : idle_process;
}

void scheduler_tick(void) {

    process_reap_terminated();

    if(!current_process) {
        return;
    }

    current_process->cpu_ticks++;
    quantum_counter++;
    if(quantum_counter < SCHEDULER_QUANTUM) {
        return;
    }
    process_t* next = scheduler_next();

    if(next && next != current_process) {
        process_switch_to(next);
    } else {
        quantum_counter = 0;
    }
}

void scheduler_note_switch(process_t* previous, process_t* next) {
    if (previous) {
        previous->last_slice_ticks = quantum_counter;
        if (previous->state == PROCESS_RUNNING) {
            previous->ready_since = pit_get_ticks();
        }
    }
    quantum_counter = 0;
    next->woke_from_block = 0;
    if (policy == SCHEDULER_YASTRA) {
        next->yastra_dispatches++;
    } else {
        next->rr_dispatches++;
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
        process->ready_since = pit_get_ticks();
        process->woke_from_block = 1;
        process->state = PROCESS_READY;
    }
}

void scheduler_set_idle(process_t* process) {
    idle_process = process;
}
