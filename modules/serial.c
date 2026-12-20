#include "kernel/console.h"

#define COM1          0x3F8
#define UART_DATA     0
#define UART_IER      1
#define UART_FIFO     2
#define UART_LCR      3
#define UART_MCR      4
#define UART_LSR      5
#define UART_SCRATCH  7

#define UART_LCR_DLAB (1U << 7)
#define UART_LCR_8N1  3U
#define UART_LSR_DATA (1U << 0)
#define UART_LSR_ERR  0x1EU
#define UART_LSR_THRE (1U << 5)

static int previous_cr;

static void uart_write(unsigned short offset, unsigned char value) {
    unsigned short port = COM1 + offset;
    __asm__ volatile("outb %0, %1" :: "a"(value), "Nd"(port));
}

static unsigned char uart_read(unsigned short offset) {
    unsigned short port = COM1 + offset;
    unsigned char value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void serial_send(char value) {
    for (unsigned int retry = 0; retry < 100000U; retry++) {
        if (uart_read(UART_LSR) & UART_LSR_THRE) {
            uart_write(UART_DATA, (unsigned char)value);
            return;
        }
    }
}

static void serial_write(char value) {
    if (value == '\n') {
        serial_send('\r');
    }
    serial_send(value);
}

static void serial_clear(void) {
    const char* sequence = "\x1B[2J\x1B[H";
    while (*sequence) {
        serial_send(*sequence++);
    }
}

static int serial_read(void) {
    unsigned char status = uart_read(UART_LSR);
    if (!(status & UART_LSR_DATA)) {
        return -1;
    }

    unsigned char value = uart_read(UART_DATA);
    if ((status & UART_LSR_ERR) || (previous_cr && value == '\n')) {
        previous_cr = 0;
        return -1;
    }
    previous_cr = value == '\r';
    if (previous_cr) {
        return '\n';
    }
    if (value == 127) {
        return '\b';
    }
    if (value == '\n' || value == '\b' || value == '\t' || (value >= ' ' && value < 127)) {
        return value;
    }
    return -1;
}

static const console_driver_t serial_console = {
    .abi_version = CONSOLE_ABI_VERSION,
    .write_char = serial_write,
    .clear = serial_clear,
    .read_char = serial_read,
};

int module_init(void) {
    unsigned char original = uart_read(UART_SCRATCH);
    uart_write(UART_SCRATCH, 0x5A);
    int present = uart_read(UART_SCRATCH) == 0x5A;
    uart_write(UART_SCRATCH, original);
    if (!present) {
        return -1;
    }

    uart_write(UART_LCR, UART_LCR_8N1);
    uart_write(UART_IER, 0);
    uart_write(UART_LCR, UART_LCR_DLAB | UART_LCR_8N1);
    uart_write(UART_DATA, 1);   /* 115200 baud divisor. */
    uart_write(UART_IER, 0);
    uart_write(UART_LCR, UART_LCR_8N1);
    uart_write(UART_FIFO, 0x07);
    uart_write(UART_MCR, 0x03);
    previous_cr = 0;
    return console_register_serial(&serial_console);
}

int module_deinit(void) {
    int result = console_unregister_serial(&serial_console);
    if (result == 0) {
        uart_write(UART_FIFO, 0);
        uart_write(UART_MCR, 0);
    }
    return result;
}
