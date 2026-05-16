#include "filter_lib.h"

void lpf_init(low_pass_filter_t *filter, float time_constant_s)
{
    filter->time_constant_s = time_constant_s;
    filter->state = 0.0f;
    filter->initialized = false;
}

void lpf_reset(low_pass_filter_t *filter, float state)
{
    filter->state = state;
    filter->initialized = true;
}

float lpf_update(low_pass_filter_t *filter, float input, float dt_s)
{
    if (!filter->initialized || dt_s <= 0.0f || filter->time_constant_s <= 0.0f) {
        filter->state = input;
        filter->initialized = true;
        return filter->state;
    }

    const float alpha = dt_s / (filter->time_constant_s + dt_s);
    filter->state += alpha * (input - filter->state);
    return filter->state;
}
