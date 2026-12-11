/* P3 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed> <style>     n 决定规模
 *   style 0 = 解码：  T = min(max(n / 256, 1), 16)，N = n，        K = n，        路由均匀
 *   style 1 = 均衡：  T = max(n / 16, 1)，          N = ⌈n / 2⌉，  K = ⌈n / 2⌉，  路由均匀
 *   style 2 = 倾斜：  同 style 1，但一半 token 的首选专家是 0 号
 * n = 4096 时依次为 T=16、N=K=4096（权重 128 MB），以及 T=256、N=K=2048（权重 32 MB）。
 * 两个专家互不相同；gate[2t] 在 [128, 255] 上均匀分布，gate[2t+1] = 256 − gate[2t]。
 * X、W 的元素在 [-128, 127] 上均匀分布；mult 在 [2^30, 2^31) 上均匀分布；
 * shift 由 K 决定，使输出大致分布在 ±40 附近，少量元素饱和。
 *
 * 协议与 P1 相同：生成输入 → 写 'R' → 等 'G' → 才 dlopen 学生代码并调用
 * run_kernel → 把 Y 的原始字节写到 stdout。计时在进程外。 */
#include "handshake.h"   /* 必须是第一个 include */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "kernel.h"

typedef void (*kernel_fn)(int, int, int, const int8_t *, const int8_t *, const int32_t *, int,
                          const uint8_t *, const uint8_t *, int8_t *);

static uint64_t st;
static uint64_t rnd64(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; }

static void *must_alloc(size_t bytes)
{
    void *p = malloc(bytes ? bytes : 1);
    if (!p) exit(2);
    return p;
}

static void fill_bytes(int8_t *p, long n)
{
    long i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t r = rnd64();
        memcpy(p + i, &r, 8);
    }
    for (uint64_t r = rnd64(); i < n; i++, r >>= 8) p[i] = (int8_t)r;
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
    long n = atol(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    int style = atoi(argv[4]);
    if (n < 1 || n > 4096 || st == 0 || style < 0 || style > 2) return 2;
    int T, N, K;
    if (style == 0) { T = (int)(n / 256); T = T < 1 ? 1 : T > 16 ? 16 : T; N = (int)n; K = (int)n; }
    else { T = (int)(n / 16); T = T < 1 ? 1 : T; N = (int)((n + 1) / 2); K = (int)((n + 1) / 2); }

    int8_t *X = must_alloc((size_t)T * K), *W = must_alloc((size_t)EXPERTS * N * K);
    int32_t *mult = must_alloc(sizeof(int32_t) * EXPERTS * N);
    uint8_t *expert = must_alloc(2 * (size_t)T), *gate = must_alloc(2 * (size_t)T);
    int8_t *Y = must_alloc((size_t)T * N);
    fill_bytes(X, (long)T * K);
    fill_bytes(W, (long)EXPERTS * N * K);
    for (long i = 0; i < (long)EXPERTS * N; i++) mult[i] = (int32_t)((1u << 30) + (uint32_t)(rnd64() >> 34));
    for (int t = 0; t < T; t++) {
        int e0 = style == 2 && (rnd64() >> 63) ? 0 : (int)(rnd64() % EXPERTS);
        int e1 = (int)(rnd64() % (EXPERTS - 1));
        if (e1 >= e0) e1++;
        int g = 128 + (int)(rnd64() % 128);
        expert[2 * t] = (uint8_t)e0; expert[2 * t + 1] = (uint8_t)e1;
        gate[2 * t] = (uint8_t)g; gate[2 * t + 1] = (uint8_t)(256 - g);
    }
    /* The sum of K products of uniform int8 values has a standard deviation
     * of about 5476·√K; with mult ≈ 1.5·2^30 this shift scales it to ~40. */
    int shift = 31;
    for (;;) {
        double scale = (double)(1ull << (shift - 30)) * 40.0;     /* compare squares: no libm */
        if (scale * scale >= 8214.0 * 8214.0 * K) break;
        shift++;
    }
    memset(Y, 0xa5, (size_t)T * N);

    if (handshake() != 0) return 2;

    void *lib = dlopen(kernel_path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return 3;
    }
    kernel_fn run = (kernel_fn)dlsym(lib, "run_kernel");
    if (!run) {
        fprintf(stderr, "dlsym run_kernel: %s\n", dlerror());
        return 3;
    }
    run(T, N, K, X, W, mult, shift, expert, gate, Y);

    result_header((size_t)T * N);
    write_all(Y, (size_t)T * N);
    return 0;
}
