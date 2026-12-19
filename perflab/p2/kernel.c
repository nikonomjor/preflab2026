#include "kernel.h"
#include <immintrin.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const FactTable *f;
    const uint64_t *table;
    size_t mask;
    int64_t lo, hi;
    int64_t rev[NATIONS][YEARS], cnt[NATIONS][YEARS];
} Job;

static inline void probe(Job *j, int64_t i)
{
    const FactTable *f = j->f;
    uint32_t key = f->cust_key[i];
    size_t pos = key & j->mask;
    uint64_t entry;
    while ((entry = j->table[pos])) {
        if ((uint32_t)entry == key) {
            unsigned g = (entry >> 32) - 1;
            uint32_t d = f->date[i];
            // Jan 1 offsets, including the leap days in 1992 and 1996.
            int y = (d >= 366) + (d >= 731) + (d >= 1096) +
                    (d >= 1461) + (d >= 1827) + (d >= 2192);
            j->rev[g][y] += (int64_t)f->price[i] * (100 - f->discount[i]);
            j->cnt[g][y]++;
            break;
        }
        pos = (pos + 1) & j->mask;
    }
}

static void *worker(void *arg)
{
    Job *j = arg;
    const uint8_t *q = j->f->quantity;
    int64_t i = j->lo;
    for (; i <= j->hi - 32; i += 32) {
        __m256i v = _mm256_loadu_si256((const __m256i *)(q+i));
        unsigned bits = _mm256_movemask_epi8(_mm256_cmpgt_epi8(_mm256_set1_epi8(25), v));
        while (bits) {
            probe(j, i + __builtin_ctz(bits));
            bits &= bits - 1;
        }
    }
    for (; i < j->hi; i++) if (q[i] < 25) probe(j, i);
    return NULL;
}

void run_query(const FactTable *fact, const CustomerTable *cust,
               int64_t revenue[NATIONS][YEARS], int64_t count[NATIONS][YEARS])
{
    size_t selected = 0;
    for (int64_t i = 0; i < cust->n; i++) selected += cust->segment[i] == 1;
    size_t cap = 1;
    while (cap < 4 * selected) cap *= 2;
    uint64_t *table = calloc(cap, sizeof(*table));
    if (!table) abort();
    // Store nation+1 above the unmodified key so key zero is valid.
    for (int64_t i = 0; i < cust->n; i++) {
        if (cust->segment[i] != 1) continue;
        uint32_t key = cust->key[i];
        size_t pos = key & (cap-1);
        while (table[pos]) pos = (pos+1) & (cap-1);
        table[pos] = ((uint64_t)(cust->nation[i]+1) << 32) | key;
    }
    Job jobs[4] = {0};
    int p = fact->n >= 32768 ? 4 : 1;
    for (int i = 0; i < p; i++) {
        jobs[i].f = fact;
        jobs[i].table = table;
        jobs[i].mask = cap-1;
        jobs[i].lo = fact->n*i/p;
        jobs[i].hi = fact->n*(i+1)/p;
    }
    pthread_t threads[3];
    int started[3];
    for (int i = 1; i < p; i++) {
        started[i-1] = !pthread_create(&threads[i-1], NULL, worker, &jobs[i]);
        if (!started[i-1]) worker(&jobs[i]);
    }
    worker(&jobs[0]);
    for (int i = 1; i < p; i++)
        if (started[i-1]) pthread_join(threads[i-1], NULL);
    for (int g = 0; g < NATIONS; g++)
        for (int y = 0; y < YEARS; y++) {
            revenue[g][y] = count[g][y] = 0;
            for (int i = 0; i < p; i++) {
                revenue[g][y] += jobs[i].rev[g][y];
                count[g][y] += jobs[i].cnt[g][y];
            }
        }
    free(table);
}
