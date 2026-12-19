#include "kernel.h"
double run_kernel(const uint8_t *a, const int32_t *b, int n, int m, weight_fn w)
{
    // All partial sums are below 2^44, hence exactly representable in double.
    int64_t bias = 0;
    for (int j = 0; j < m; j++) bias += b[j];
    int64_t total = bias * n;
    for (int i = 0; i < n; i++) {
        int64_t row = 0;
        for (int j = 0; j < m; j++) row += a[j];
        total += row * w(i);
        a += m;
    }
    return (double)total;
}
