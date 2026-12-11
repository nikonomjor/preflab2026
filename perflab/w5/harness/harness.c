/* W5 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed>
 *
 * 生成输入 → 写 'R' → 等 'G' → dlopen 学生代码并调用 run_kernel →
 * 把返回值和 out[0 .. n/STRIDE) 的原始字节写到 stdout。 */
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
    if (argc != 4) return 2;
    long n = atol(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    if (n < 1 || n > (1L << 26) || st == 0) return 2;

    uint8_t *c = malloc((size_t)n);
    long m = n / STRIDE;
    uint32_t *out = malloc((size_t)(m ? m : 1) * sizeof(uint32_t));
    static uint32_t ta[256], tb[256];
    if (!c || !out) return 2;
    for (int k = 0; k < 256; k++) {
        uint64_t r = rnd64();
        ta[k] = (uint32_t)r | 1u;              /* 奇数：mod 2^32 下可逆，复合不会塌缩成常数 */
        tb[k] = (uint32_t)(r >> 32);
    }
    for (long i = 0; i < n; i++) c[i] = (uint8_t)(rnd64() >> 56);
    memset(out, 0x5a, (size_t)(m ? m : 1) * sizeof(uint32_t));
    uint32_t y0 = (uint32_t)rnd64();

    if (handshake() != 0) return 2;

    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 3; }
    uint32_t (*fn)(const uint8_t *, long, const uint32_t *, const uint32_t *, uint32_t, uint32_t *) =
        (uint32_t (*)(const uint8_t *, long, const uint32_t *, const uint32_t *, uint32_t, uint32_t *))dlsym(lib, "run_kernel");
    if (!fn) { fprintf(stderr, "dlsym run_kernel: %s\n", dlerror()); return 3; }
    uint32_t last = fn(c, n, ta, tb, y0, out);
    result_header(sizeof last + (uint64_t)m * sizeof(uint32_t));
    write_all(&last, sizeof last);
    write_all(out, (size_t)m * sizeof(uint32_t));
    return 0;
}
