#include "kernel.h"

uint64_t run_kernel(const uint32_t *a, long n)
{
    uint64_t s = 0;
    for (long i = 0; i < n; i++)
        s += elem(a[i]);
    return s;
}
