#include "kernel.h"
#include <pthread.h>
#include <stdlib.h>

typedef struct {
    const uint8_t *c;
    const uint32_t *ta, *tb;
    uint32_t *mul, *add;
    long lo, hi;
} Job;

static void *worker(void *arg)
{
    Job *j = arg;
    for (long k = j->lo; k < j->hi; k++) {
        const uint8_t *s = j->c + k * STRIDE;
        // Four independent affine maps, composed in stream order.
        uint32_t a[4] = {1,1,1,1}, b[4] = {0};
        for (int i = 0; i < STRIDE/4; i++) {
#pragma unroll
            for (int r = 0; r < 4; r++) {
                unsigned x = s[r * (STRIDE/4) + i];
                uint32_t m = j->ta[x];
                a[r] *= m;
                b[r] = b[r] * m + j->tb[x];
            }
        }
        for (int r = 1; r < 4; r++) {
            b[0] = b[0] * a[r] + b[r];
            a[0] *= a[r];
        }
        j->mul[k] = a[0];
        j->add[k] = b[0];
    }
    return NULL;
}

uint32_t run_kernel(const uint8_t *c, long n, const uint32_t ta[256], const uint32_t tb[256],
                    uint32_t y, uint32_t *out)
{
    long blocks = n / STRIDE;
    uint32_t *mul = malloc(blocks * sizeof(*mul));
    if (!mul && blocks) abort();
    Job jobs[4];
    int p = blocks >= 128 ? 4 : 1;
    for (int i = 0; i < p; i++)
        jobs[i] = (Job){c, ta, tb, mul, out, blocks*i/p, blocks*(i+1)/p};
    pthread_t threads[3];
    int started[3];
    for (int i = 1; i < p; i++) {
        started[i-1] = !pthread_create(&threads[i-1], NULL, worker, &jobs[i]);
        if (!started[i-1]) worker(&jobs[i]);
    }
    worker(&jobs[0]);
    for (int i = 1; i < p; i++)
        if (started[i-1]) pthread_join(threads[i-1], NULL);
    for (long i = 0; i < blocks; i++) out[i] = y = mul[i] * y + out[i];
    free(mul);
    for (long i = blocks * STRIDE; i < n; i++) y = ta[c[i]] * y + tb[c[i]];
    return y;
}

