#include "kernel.h"
int64_t run_kernel(const int32_t *a, int n)
{
    int64_t sum = 0;
    for (int i = 0; i < n; i++)
        sum += (int64_t)a[i] * a[i];
    return sum;
}

