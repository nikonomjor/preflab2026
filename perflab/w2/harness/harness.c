/* W2 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed> <style>
 *   style 0 = 随机：每个元素的正负各一半，毫无规律
 *   style 1 = 成段：连续一段同号，段长在 1..4000 之间随机
 *
 * 生成输入 → 写 'R' → 等 'G' → dlopen 学生代码并调用 run_kernel →
 * 把 k 和 out[0..k) 的校验值写到 stdout。 */
#include "handshake.h"   /* 必须是第一个 include */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "kernel.h"

static uint64_t st;
static uint64_t rnd64(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; }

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
    long n = atol(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    int style = atoi(argv[4]);
    if (n < 1 || n > (1L << 26) || st == 0 || style < 0 || style > 1) return 2;

    int32_t *a = malloc((size_t)n * sizeof(int32_t));
    int32_t *out = malloc((size_t)n * sizeof(int32_t));
    if (!a || !out) return 2;
    int sign = 1;
    long left = 0;
    for (long i = 0; i < n; i++) {
        uint64_t r = rnd64();
        int32_t mag = (int32_t)(r % 1000000);           /* 0 也会出现，0 不算大于 0 */
        if (style == 0) {
            sign = (r >> 40) & 1 ? 1 : -1;
        } else if (left-- == 0) {
            sign = -sign;
            left = (long)((r >> 40) % 4000);
        }
        a[i] = sign * mag;
    }
    memset(out, 0x5a, (size_t)n * sizeof(int32_t));     /* 预先触碰页面，缺页不算进学生的时间 */

    if (handshake() != 0) return 2;

    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 3; }
    long (*fn)(const int32_t *, long, int32_t *) = (long (*)(const int32_t *, long, int32_t *))dlsym(lib, "run_kernel");
    if (!fn) { fprintf(stderr, "dlsym run_kernel: %s\n", dlerror()); return 3; }
    long k = fn(a, n, out);
    /* 与位置相关的校验值：顺序错、值错、少写多写都会改变它。k 越界时只报 k。 */
    uint64_t h0 = 0, h1 = 0;
    for (long i = 0; k >= 0 && k <= n && i < k; i++) {
        uint64_t v = (uint32_t)out[i];
        h0 += v * (uint64_t)(2 * i + 1);
        h1 ^= (v + (uint64_t)i) * 0x9e3779b97f4a7c15ull;
    }
    result_header(sizeof k + sizeof h0 + sizeof h1);
    write_all(&k, sizeof k);
    write_all(&h0, sizeof h0);
    write_all(&h1, sizeof h1);
    return 0;
}
