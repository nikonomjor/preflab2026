#include "kernel.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *img;
    int w, h;
    uint32_t *tiles;
    atomic_int *next;
    uint32_t hist[256];
} Job;

static inline int clamp(int y, int h)
{
    return y < 0 ? 0 : y >= h ? h-1 : y;
}

// Vertical convolution first. Keep full precision until both passes finish.
static void blur_row(const uint8_t *img, int w, int h, int y,
                     uint16_t *restrict tmp, int16_t *restrict dst)
{
    const uint8_t *r[5];
    for (int i = 0; i < 5; i++) r[i] = img + (long)clamp(y+i-2,h)*w;
    for (int x = 0; x < w; x++)
        tmp[x] = r[0][x] + r[4][x] + 4*(r[1][x]+r[3][x]) + 6*r[2][x];
    tmp[-2] = tmp[-1] = tmp[0];
    tmp[w+1] = tmp[w] = tmp[w-1];
    for (int x = 0; x < w; x++)
        dst[x] = (tmp[x-2]+tmp[x+2]+4*(tmp[x-1]+tmp[x+1])+6*tmp[x]+128) >> 8;
    dst[-1] = dst[0];
    dst[w] = dst[w-1];
}

static void *worker(void *arg)
{
    Job *j = arg;
    int w = j->w, h = j->h, pitch = w+4, tw = (w-1)/TILE+1;
    uint16_t *tmp = malloc(pitch*sizeof(*tmp));
    int16_t *blur = malloc((TILE+4L)*pitch*sizeof(*blur));
    int *mag = calloc((TILE+2L)*pitch, sizeof(*mag));
    int *offset = malloc((long)TILE*pitch*sizeof(*offset));
    if (!tmp || !blur || !mag || !offset) abort();
    for (;;) {
        int top = atomic_fetch_add_explicit(j->next, TILE, memory_order_relaxed);
        if (top >= h) break;
        int rows = h-top < TILE ? h-top : TILE;
        // Two halo rows for blur, one for Sobel. Clamp the blur row itself.
        for (int r = -2; r < rows+2; r++)
            blur_row(j->img,w,h,clamp(top+r,h),tmp+2,blur+(long)(r+2)*pitch+1);
        for (int r = -1; r <= rows; r++) {
            int *s = mag+(long)(r+1)*pitch+1;
            if (top+r < 0 || top+r >= h) {
                memset(s,0,w*sizeof(*s));
                continue;
            }
            const int16_t *a = blur+(long)(r+1)*pitch+1, *b = a+pitch, *c = b+pitch;
            int *dir = offset+(long)(r < 0 || r == rows ? 0 : r)*pitch;
            for (int x = 0; x < w; x++) {
                int gx = a[x+1]+2*b[x+1]+c[x+1]-a[x-1]-2*b[x-1]-c[x-1];
                int gy = c[x-1]+2*c[x]+c[x+1]-a[x-1]-2*a[x]-a[x+1];
                s[x] = gx*gx + gy*gy;
                if (r >= 0 && r < rows) {
                    int ax = abs(gx), ay = abs(gy);
                    dir[x] = 12*ay <= 5*ax ? 1 : 12*ax <= 5*ay ? pitch :
                             pitch + ((gx > 0) == (gy > 0) ? 1 : -1);
                }
            }
        }
        uint32_t *tiles = j->tiles+(long)(top/TILE)*tw;
        memset(tiles,0,tw*sizeof(*tiles));
        for (int r = 0; r < rows; r++) {
            const int *s = mag+(long)(r+1)*pitch+1, *dir = offset+(long)r*pitch;
            for (int x = 0; x < w; x++) {
                int v = s[x];
                // Below 255^2, float sqrt cannot round across an integer boundary.
                int bin = (int)__builtin_sqrtf((float)v);
                j->hist[bin > 255 ? 255 : bin]++;
                int d = dir[x];
                tiles[x/TILE] += (v >= EDGE_T*EDGE_T) & (v > s[x-d]) & (v >= s[x+d]);
            }
        }
    }
    free(tmp);
    free(blur);
    free(mag);
    free(offset);
    return NULL;
}

void run_kernel(const uint8_t *img, int W, int H, uint32_t hist[256], uint32_t *tiles)
{
    atomic_int next = 0;
    Job jobs[4];
    int p = H >= 4*TILE && (long)W*H >= 65536 ? 4 : 1;
    for (int i = 0; i < p; i++) jobs[i] = (Job){img,W,H,tiles,&next,{0}};
    pthread_t threads[3];
    int started[3];
    for (int i = 1; i < p; i++) {
        started[i-1] = !pthread_create(&threads[i-1], NULL, worker, &jobs[i]);
        if (!started[i-1]) worker(&jobs[i]);
    }
    worker(&jobs[0]);
    for (int i = 1; i < p; i++)
        if (started[i-1]) pthread_join(threads[i-1], NULL);
    for (int i = 0; i < 256; i++) {
        hist[i] = 0;
        for (int t = 0; t < p; t++) hist[i] += jobs[t].hist[i];
    }
}

