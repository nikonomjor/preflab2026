#include "kernel.h"

double run_kernel(const uint8_t *a, const int32_t *b, int n, int m, weight_fn w)
{
    double total = 0;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < m; j++)
            total += (double)(a[(long)i * m + j] * w(i) + b[j]);
    return total;
}
