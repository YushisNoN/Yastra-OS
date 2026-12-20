#include "pit.h"
#include "idt.h"
#include "print.h"
#include "../../../drivers/keyboard/keyboard.h"
#include "kernel/process/scheduler.h"
#include "kernel/console.h"
#include "kernel/syscall/syscall.h"

extern void irq0_stub(void);

static volatile unsigned int system_ticks = 0;

static unsigned int timer_freq = 0;


void pit_irq_handler(void) {
    system_ticks++;
    for (unsigned int i = 0; i < 16; i++) {
        int value = console_read_char();
        if (value < 0) {
            break;
        }
        keyboard_buffer_push((char)value);
        syscall_wake_reader();
    }
    write_port(0x20, 0x20);

    scheduler_tick();
}

void pit_init(unsigned int frequency) {
    if (frequency == 0) {
        return;
    }

    timer_freq = frequency;

    unsigned int divisor = PIT_BASE_FREQ / frequency;
    if (divisor == 0) {
        divisor = 1;
    }
    if (divisor > 0xFFFFU) {
        divisor = 0xFFFFU;
    }

    idt_set_entry(0x20, (unsigned long)irq0_stub, 0x08, 0x8E);

    write_port(PIT_COMMAND, PIT_CMD_MODE3);
    write_port(PIT_CHANNEL0, (unsigned char)(divisor & 0xFFU));
    write_port(PIT_CHANNEL0, (unsigned char)((divisor >> 8) & 0xFFU));

    unsigned char mask = read_port(0x21);
    mask &= ~(1 << 0);
    write_port(0x21, mask);
    kprintf("PIT init\n");
}

unsigned int pit_get_ticks(void) {
    return system_ticks;
}

void pit_sleep_ms(unsigned int ms) {
    if (timer_freq == 0) {
        return;
    }

    unsigned int ticks_to_wait = (ms / 1000U) * timer_freq + ((ms % 1000U) * timer_freq) / 1000U;
    if (ticks_to_wait == 0 && ms > 0) {
        ticks_to_wait = 1;
    }

    unsigned int target = system_ticks + (unsigned int)ticks_to_wait;
    while (system_ticks < target) {
        __asm__ volatile ("hlt");
    }
}

unsigned int get_freq() {
    return timer_freq;
}
