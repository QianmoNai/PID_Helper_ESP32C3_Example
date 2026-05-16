#pragma once

#include <stdbool.h>

typedef struct {
    float time_constant_s;
    float state;
    bool initialized;
} low_pass_filter_t;

void lpf_init(low_pass_filter_t *filter, float time_constant_s);
float lpf_update(low_pass_filter_t *filter, float input, float dt_s);
void lpf_reset(low_pass_filter_t *filter, float state);
