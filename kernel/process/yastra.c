#include "kernel/process/yastra.h"

static unsigned int limit(unsigned int value, unsigned int maximum) {
    return value < maximum ? value : maximum;
}

int yastra_score(unsigned int ready_ticks, unsigned int recent_cpu_ticks, int woke_from_block) {
    // Integer 3-3-1 ReLU network. The initial coefficients are set by hand.
    static const int weights[3][3] = {{2, -1, 0}, {1, -3, 2}, {1, 0, 2}};
    static const int bias[3] = {-8, 4, -14};
    static const int output_weights[3] = {2, 1, 2};
    const int inputs[3] = {
        (int)limit(ready_ticks, 32),
        (int)limit(recent_cpu_ticks, 8),
        woke_from_block ? 8 : 0,
    };

    int score = 0;
    for (unsigned int neuron = 0; neuron < 3; neuron++) {
        int activation = bias[neuron];
        for (unsigned int input = 0; input < 3; input++) {
            activation += weights[neuron][input] * inputs[input];
        }
        if (activation > 0) {
            score += output_weights[neuron] * activation;
        }
    }
    return score;
}
