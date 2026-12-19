#include "kernel.h"
#include <pthread.h>
#include <stdatomic.h>

typedef struct {
    const uint32_t *a;
    long n;
    atomic_long *next;
    uint64_t sum;
} Job;

static void *worker(void *arg)
{
    Job *job = arg;
    uint64_t sum = 0;
    for (;;) {
        long start = atomic_fetch_add_explicit(job->next, 1024, memory_order_relaxed);
        if (start >= job->n) break;
        long end = start + 1024 < job->n ? start + 1024 : job->n;
        // Group similar iteration counts so independent chains can overlap.
        uint32_t bucket[16][8];
        int used[16] = {0};
        for (long i = start; i < end; i++) {
            uint32_t x = job->a[i], b = x >> 28;
            bucket[b][used[b]++] = x;
            if (used[b] != 8) continue;
            used[b] = 0;
            uint64_t v[8];
            for (int j = 0; j < 8; j++) v[j] = bucket[b][j];
            for (unsigned t = 0; t <= b * 16; t++) {
                for (int j = 0; j < 8; j++) {
                    v[j] = v[j] * 6364136223846793005ull + 1442695040888963407ull;
                    v[j] ^= v[j] >> 29;
                }
            }
            for (int j = 0; j < 8; j++) {
                uint64_t z = v[j];
                for (unsigned t = b * 16 + 1; t <= (bucket[b][j] >> 24); t++) {
                    z = z * 6364136223846793005ull + 1442695040888963407ull;
                    z ^= z >> 29;
                }
                sum += z;
            }
        }
        for (int b = 0; b < 16; b++)
            for (int j = 0; j < used[b]; j++) sum += elem(bucket[b][j]);
    }
    job->sum = sum;
    return NULL;
}

uint64_t run_kernel(const uint32_t *a, long n)
{
    atomic_long next = 0;
    Job jobs[4];
    pthread_t threads[3];
    int p = 0;
    for (; p < 3 && n >= 4096; p++) {
        jobs[p] = (Job){a, n, &next, 0};
        if (pthread_create(&threads[p], NULL, worker, &jobs[p])) break;
    }
    jobs[p] = (Job){a, n, &next, 0};
    worker(&jobs[p]);
    uint64_t sum = jobs[p].sum;
    for (int i = 0; i < p; i++) {
        pthread_join(threads[i], NULL);
        sum += jobs[i].sum;
    }
    return sum;
}
