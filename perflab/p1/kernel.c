#include <math.h>
#include <stdlib.h>
#include "kernel.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static const int G[5] = {1, 4, 6, 4, 1};

/* s at (x, y), or 0 outside the image */
static int s_at(const int *s, int W, int H, int x, int y)
{
    if (x < 0 || x >= W || y < 0 || y >= H) return 0;
    return s[(size_t)y * W + x];
}

void run_kernel(const uint8_t *img, int W, int H, uint32_t hist[256], uint32_t *tiles)
{
    size_t n = (size_t)W * H;
    int *blur = malloc(n * sizeof(int));
    int *gxs = malloc(n * sizeof(int));
    int *gys = malloc(n * sizeof(int));
    int *s = malloc(n * sizeof(int));
    if (!blur || !gxs || !gys || !s) abort();

    /* 1. 5x5 高斯模糊 */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int sum = 0;
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++) {
                    int yy = clampi(y + dy, 0, H - 1);
                    int xx = clampi(x + dx, 0, W - 1);
                    sum += G[dy + 2] * G[dx + 2] * img[(size_t)yy * W + xx];
                }
            blur[(size_t)y * W + x] = (sum + 128) >> 8;
        }

    /* 2. Sobel */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int y0 = clampi(y - 1, 0, H - 1), y2 = clampi(y + 1, 0, H - 1);
            int x0 = clampi(x - 1, 0, W - 1), x2 = clampi(x + 1, 0, W - 1);
#define P(r, c) blur[(size_t)(r) * W + (c)]
            int gx = (P(y0, x2) + 2 * P(y, x2) + P(y2, x2)) - (P(y0, x0) + 2 * P(y, x0) + P(y2, x0));
            int gy = (P(y2, x0) + 2 * P(y2, x) + P(y2, x2)) - (P(y0, x0) + 2 * P(y0, x) + P(y0, x2));
#undef P
            size_t i = (size_t)y * W + x;
            gxs[i] = gx;
            gys[i] = gy;
            s[i] = gx * gx + gy * gy;
        }

    /* 3. 直方图 */
    for (int i = 0; i < 256; i++) hist[i] = 0;
    for (size_t i = 0; i < n; i++) {
        int m = (int)sqrt((double)s[i]);
        hist[m > 255 ? 255 : m]++;
    }

    /* 4 + 5. 非极大值抑制，按块统计保留下来的像素 */
    int TW = (W + TILE - 1) / TILE, TH = (H + TILE - 1) / TILE;
    for (int i = 0; i < TW * TH; i++) tiles[i] = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            size_t i = (size_t)y * W + x;
            int v = s[i];
            if (v < EDGE_T * EDGE_T) continue;
            int gx = gxs[i], gy = gys[i];
            int ax = abs(gx), ay = abs(gy);
            int a, b;
            if (12 * ay <= 5 * ax) {
                a = s_at(s, W, H, x - 1, y);
                b = s_at(s, W, H, x + 1, y);
            } else if (12 * ax <= 5 * ay) {
                a = s_at(s, W, H, x, y - 1);
                b = s_at(s, W, H, x, y + 1);
            } else if ((gx > 0) == (gy > 0)) {
                a = s_at(s, W, H, x - 1, y - 1);
                b = s_at(s, W, H, x + 1, y + 1);
            } else {
                a = s_at(s, W, H, x + 1, y - 1);
                b = s_at(s, W, H, x - 1, y + 1);
            }
            if (v > a && v >= b) tiles[(y / TILE) * TW + x / TILE]++;
        }

    free(blur);
    free(gxs);
    free(gys);
    free(s);
}
