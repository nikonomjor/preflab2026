#include "kernel.h"
#include <immintrin.h>
#include <stdlib.h>

void run_kernel(const int32_t *A, const int32_t *B, int64_t *C, int n)
{
    // Pack adjacent k values together for signed 16-bit multiply-add.
    // Each dot product is bounded by 2048 * 50 * 50.
    int pitch = (n + 15) & ~15;
    int16_t *packed = calloc((size_t)pitch * (n + 1), sizeof(*packed));
    if (!packed) abort();
    for (int k = 0; k < n; k++)
        for (int j = 0; j < n; j++)
            packed[(k & ~1) * pitch + 2*j + (k & 1)] = B[k*n + j];

    for (int i = 0; i < n; i++) {
        int32_t acc[2048] = {0};
        for (int k = 0; k < n; k += 2) {
            uint32_t pair = (uint16_t)A[i*n+k];
            if (k+1 < n) pair |= (uint32_t)A[i*n+k+1] << 16;
            __m256i a = _mm256_set1_epi32(pair);
            for (int j = 0; j < pitch; j += 8) {
                __m256i b = _mm256_loadu_si256((const __m256i *)(packed + k*pitch + 2*j));
                __m256i *dst = (__m256i *)(acc + j);
                _mm256_storeu_si256(dst, _mm256_add_epi32(_mm256_loadu_si256(dst),
                                                         _mm256_madd_epi16(a, b)));
            }
        }
        for (int j = 0; j < n; j++) C[i*n+j] = acc[j];
    }
    free(packed);
}
