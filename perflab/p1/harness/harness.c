/* P1 v2 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed> <style>   图像尺寸 W=n, H=n-n/4
 *   style 0 平滑背景 + 几何图形（边缘少）
 *   style 1 小色块纹理（边缘多、梯度分布广）
 *   style 2 上半纹理、下半平滑（行与行之间工作量不均）
 *
 * 协议（与 evaluate.py 配合）：
 *   1. 按种子生成输入，输出缓冲区填垃圾值；
 *   2. 向 stdout 写一个字节 'R'，然后阻塞读 stdin，等待 'G'；
 *   3. 收到 'G' 后才 dlopen 学生的 kernel.so —— 学生代码（包括 constructor）
 *      全部发生在计时区间内，不能在计时开始前预先启动线程或预计算；
 *   4. 调用 run_kernel，把 hist 与 tiles 的原始字节写到 stdout 后退出。
 * 计时由 evaluate.py 在进程外完成：从写出 'G' 到进程退出。 */
#include "handshake.h"   /* 必须是第一个 include */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "kernel.h"

#ifndef TEXTURE_CONTRAST
#define TEXTURE_CONTRAST 40
#endif

typedef void (*kernel_fn)(const uint8_t *, int, int, uint32_t[256], uint32_t *);

static uint64_t st;
static uint32_t rnd(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return (uint32_t)(st >> 32); }

static void gen_smooth(short *v, int W, int H)
{
    int bx = rnd() % 5, by = rnd() % 5, base = 20 + rnd() % 40;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            v[(size_t)y * W + x] = (short)(base + (int)((long)x * bx * 20 / W) + (int)((long)y * by * 20 / H));
    int shapes = 8 + (int)((long)W * H / 65536);
    for (int s = 0; s < shapes; s++) {
        int cx = rnd() % W, cy = rnd() % H;
        int r = 2 + (int)(rnd() % (unsigned)(W / 16 + 1));
        int val = rnd() % 256, rect = rnd() & 1;
        int y0 = cy - r < 0 ? 0 : cy - r, y1 = cy + r >= H ? H - 1 : cy + r;
        int x0 = cx - r < 0 ? 0 : cx - r, x1 = cx + r >= W ? W - 1 : cx + r;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++)
                if (rect || (long)(x - cx) * (x - cx) + (long)(y - cy) * (y - cy) <= (long)r * r)
                    v[(size_t)y * W + x] = (short)val;
    }
}

/* Blocks of 3..8 pixels with independent intensities around a random base. */
static void gen_texture(short *v, int W, int H)
{
    int base = 90 + rnd() % 60;
    for (int by = 0; by < H;) {
        int bh = 3 + rnd() % 6;
        for (int bx = 0; bx < W;) {
            int bw = 3 + rnd() % 6;
            short val = (short)(base + (int)(rnd() % (2 * TEXTURE_CONTRAST + 1)) - TEXTURE_CONTRAST);
            for (int y = by; y < by + bh && y < H; y++)
                for (int x = bx; x < bx + bw && x < W; x++)
                    v[(size_t)y * W + x] = val;
            bx += bw;
        }
        by += bh;
    }
}

static void gen(uint8_t *img, int W, int H, int style)
{
    short *v = malloc((size_t)W * H * sizeof(short));
    if (!v) exit(2);
    if (style == 0) {
        gen_smooth(v, W, H);
    } else if (style == 1) {
        gen_texture(v, W, H);
    } else {
        int top = H / 2;
        gen_texture(v, W, top);
        if (H - top > 0) gen_smooth(v + (size_t)top * W, W, H - top);
    }
    for (size_t i = 0; i < (size_t)W * H; i++) {
        int p = v[i] + (int)(rnd() % 17) - 8;
        img[i] = (uint8_t)(p < 0 ? 0 : p > 255 ? 255 : p);
    }
    free(v);
}

static void write_all(const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = write(STDOUT_FILENO, p, len);
        if (n <= 0) exit(2);
        p += n;
        len -= (size_t)n;
    }
}

int main(int argc, char **argv)
{
    if (argc != 5) return 2;
    const char *kernel_path = argv[1];
    int n = atoi(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    int style = atoi(argv[4]);
    if (n < 1 || n > 16384 || st == 0 || style < 0 || style > 2) return 2;
    int W = n, H = n - n / 4;
    size_t ntiles = (size_t)((W + TILE - 1) / TILE) * (size_t)((H + TILE - 1) / TILE);

    uint8_t *img = malloc((size_t)W * H);
    uint32_t *hist = malloc(256 * sizeof(uint32_t));
    uint32_t *tiles = malloc(ntiles * sizeof(uint32_t));
    if (!img || !hist || !tiles) return 2;
    gen(img, W, H, style);
    memset(hist, 0xa5, 256 * sizeof(uint32_t));
    memset(tiles, 0xa5, ntiles * sizeof(uint32_t));

    if (handshake() != 0) return 2;

    void *lib = dlopen(kernel_path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return 3;
    }
    kernel_fn run_kernel_fn = (kernel_fn)dlsym(lib, "run_kernel");
    if (!run_kernel_fn) {
        fprintf(stderr, "dlsym run_kernel: %s\n", dlerror());
        return 3;
    }
    run_kernel_fn(img, W, H, hist, tiles);

    result_header(256 * sizeof(uint32_t) + (uint64_t)ntiles * sizeof(uint32_t));
    write_all(hist, 256 * sizeof(uint32_t));
    write_all(tiles, ntiles * sizeof(uint32_t));
    return 0;
}
