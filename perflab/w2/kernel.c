#include "kernel.h"
#include <immintrin.h>

long run_kernel(const int32_t *a, long n, int32_t *out)
{
    long i = 0, k = 0;
#ifdef __AVX512F__
    for (; i <= n - 16; i += 16) {
        __m512i v = _mm512_loadu_si512(a + i);
        unsigned mask = _mm512_cmpgt_epi32_mask(v, _mm512_setzero_si512());
        _mm512_mask_compressstoreu_epi32(out + k, mask, v);
        k += __builtin_popcount(mask);
    }
#endif
    for (; i < n; i++) {
        out[k] = a[i];
        k += a[i] > 0;
    }
    return k;
}

