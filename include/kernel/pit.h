#pragma once

#ifndef KERNEL_CS
#endif

#define PIT_BASE_FREQ   1193182U
#define PIT_CHANNEL0    0x40
#define PIT_COMMAND     0x43
#define PIT_CMD_MODE3   0x36
#define KERNEL_CS       0x08U


void pit_init(unsigned int frequency);
unsigned int pit_get_ticks(void);
void pit_sleep_ms(unsigned int ms);
unsigned int get_freq();

