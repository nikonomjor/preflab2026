#include "kernel.h"

uint32_t run_kernel(const uint8_t *c, long n, const uint32_t ta[256], const uint32_t tb[256], uint32_t y0,
                    uint32_t *out)
{
    uint32_t y = y0;
    for (long i = 0; i < n; i++) {
        y = ta[c[i]] * y + tb[c[i]];
        if ((i + 1) % STRIDE == 0)
            out[i / STRIDE] = y;
    }
    return y;
}
