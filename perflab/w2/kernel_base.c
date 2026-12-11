#include "kernel.h"

long run_kernel(const int32_t *a, long n, int32_t *out)
{
    long k = 0;
    for (long i = 0; i < n; i++)
        if (a[i] > 0)
            out[k++] = a[i];
    return k;
}
