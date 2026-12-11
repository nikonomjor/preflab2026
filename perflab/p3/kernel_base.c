#include "kernel.h"

void run_kernel(int T, int N, int K, const int8_t *X, const int8_t *W, const int32_t *mult, int shift,
                const uint8_t *expert, const uint8_t *gate, int8_t *Y)
{
    for (int t = 0; t < T; t++)
        for (int n = 0; n < N; n++) {
            int64_t s = 128;
            for (int i = 0; i < 2; i++) {
                int e = expert[2 * t + i];
                const int8_t *x = X + (long)t * K;
                const int8_t *w = W + ((long)e * N + n) * K;
                int32_t acc = 0;
                for (int k = 0; k < K; k++)
                    acc += x[k] * w[k];
                int64_t v = ((int64_t)acc * mult[(long)e * N + n] + (1LL << (shift - 1))) >> shift;
                s += gate[2 * t + i] * v;
            }
            s >>= 8;
            Y[(long)t * N + n] = (int8_t)(s < -128 ? -128 : s > 127 ? 127 : s);
        }
}
