typedef unsigned int uint32_t;

static uint32_t counter = 42;

int demo_init(void) {
    counter++;
    return 0;
}

int demo_deinit(void) {
    counter = 0;
    return 0;
}

