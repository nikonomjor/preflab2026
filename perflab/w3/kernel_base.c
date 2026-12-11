#include "kernel.h"

void run_kernel(const int32_t *A, const int32_t *B, int64_t *C, int n)
{
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            int64_t s = 0;
            for (int k = 0; k < n; k++)
                s += (int64_t)A[(long)i * n + k] * B[(long)k * n + j];
            C[(long)i * n + j] = s;
        }
}
