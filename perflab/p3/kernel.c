#include "kernel.h"
#include <immintrin.h>
#include <pthread.h>
#include <stdlib.h>

enum { BLOCK = 64, GROUP = 4 };

typedef struct {
    int T, N, K, shift;
    const int8_t *X, *W;
    const int32_t *mult;
    const uint8_t *expert, *gate;
    int8_t *Y;
    int id, workers;
} Job;

// Reuse each weight vector across four tokens routed to this expert.
static inline void dot4(const int8_t *x[GROUP], const int8_t *w, int K, int32_t sum[GROUP])
{
    int k = 0;
#if defined(__AVX512VNNI__) || defined(__AVXVNNI__)
    // Toggle the sign bit to form unsigned X+128. Subtract 128*sum(W)
    // before horizontal reduction, keeping all partial sums in int32.
#ifdef __AVX512VNNI__
    typedef __m512i Vec;
#define LOAD(p) _mm512_loadu_si512(p)
#define DOT _mm512_dpbusd_epi32
#define BIAS _mm512_set1_epi8(-128)
#else
    typedef __m256i Vec;
#define LOAD(p) _mm256_loadu_si256((const __m256i *)(p))
#define DOT _mm256_dpbusd_avx_epi32
#define BIAS _mm256_set1_epi8(-128)
#endif
    Vec acc[GROUP] = {0}, correction = {0};
    for (; k <= K - (int)sizeof(Vec); k += sizeof(Vec)) {
        Vec weights = LOAD(w+k);
        correction = DOT(correction, BIAS, weights);
#pragma unroll
        for (int r = 0; r < GROUP; r++)
            acc[r] = DOT(acc[r], LOAD(x[r]+k) ^ BIAS, weights);
    }
    for (int r = 0; r < GROUP; r++) {
        int32_t lanes[sizeof(Vec)/4];
#ifdef __AVX512VNNI__
        Vec v = _mm512_sub_epi32(acc[r], correction);
#else
        Vec v = _mm256_sub_epi32(acc[r], correction);
#endif
        __builtin_memcpy(lanes, &v, sizeof(v));
        sum[r] = 0;
        for (int l = 0; l < (int)(sizeof(Vec)/4); l++) sum[r] += lanes[l];
    }
#undef LOAD
#undef DOT
#undef BIAS
#else
    for (int r = 0; r < GROUP; r++) {
        int32_t s = 0;
        for (int l = 0; l < K; l++) s += x[r][l] * w[l];
        sum[r] = s;
    }
    k = K;
#endif
    for (; k < K; k++)
        for (int r = 0; r < GROUP; r++) sum[r] += x[r][k] * w[k];
}

static void *worker(void *arg)
{
    Job *j = arg;
    int64_t *partial = malloc((size_t)j->T * BLOCK * sizeof(*partial));
    long *routes = malloc(2L*j->T*sizeof(*routes));
    if (!partial || !routes) abort();
    long start[EXPERTS+1] = {0};
    for (int e = 0; e < EXPERTS; e++) {
        long end = start[e];
        for (long i = 0; i < 2L*j->T; i++)
            if (j->expert[i] == e) routes[end++] = i;
        start[e+1] = end;
    }
    // Assign disjoint output columns, so even a hot expert uses all cores.
    for (long col = j->id*BLOCK; col < j->N; col += BLOCK*j->workers) {
        int width = j->N-col < BLOCK ? j->N-col : BLOCK;
        for (long i = 0; i < (long)j->T*width; i++) partial[i] = 128;
        for (int e = 0; e < EXPERTS; e++) {
            for (long i = start[e]; i < start[e+1]; i += GROUP) {
                int len = start[e+1]-i < GROUP ? start[e+1]-i : GROUP;
                const int8_t *x[GROUP];
                for (int r = 0; r < GROUP; r++)
                    x[r] = j->X + (routes[i + (r < len ? r : 0)]/2)*j->K;
                for (int n = 0; n < width; n++) {
                    long row = (long)e*j->N + col+n;
                    int32_t sum[GROUP];
                    dot4(x, j->W+row*j->K, j->K, sum);
                    for (int r = 0; r < len; r++) {
                        long route = routes[i+r];
                        int64_t v = ((int64_t)sum[r]*j->mult[row] +
                                     (1LL << (j->shift-1))) >> j->shift;
                        partial[(route/2)*width+n] += v*j->gate[route];
                    }
                }
            }
        }
        for (long t = 0; t < j->T; t++)
            for (int n = 0; n < width; n++) {
                int64_t v = partial[t*width+n] >> 8;
                j->Y[t*j->N+col+n] = v < -128 ? -128 : v > 127 ? 127 : v;
            }
    }
    free(routes);
    free(partial);
    return NULL;
}

void run_kernel(int T, int N, int K, const int8_t *X, const int8_t *W, const int32_t *mult, int shift,
                const uint8_t *expert, const uint8_t *gate, int8_t *Y)
{
    Job jobs[4];
    int p = N >= 4*BLOCK ? 4 : 1;
    for (int i = 0; i < p; i++)
        jobs[i] = (Job){T,N,K,shift,X,W,mult,expert,gate,Y,i,p};
    pthread_t threads[3];
    int started[3];
    for (int i = 1; i < p; i++) {
        started[i-1] = !pthread_create(&threads[i-1], NULL, worker, &jobs[i]);
        if (!started[i-1]) worker(&jobs[i]);
    }
    worker(&jobs[0]);
    for (int i = 1; i < p; i++)
        if (started[i-1]) pthread_join(threads[i-1], NULL);
}

