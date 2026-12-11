/* W1 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed>     矩阵 n 行 n 列
 *
 * 生成输入 → 写 'R' → 等 'G' → dlopen 学生代码并调用 run_kernel →
 * 把结果的原始字节写到 stdout。计时在进程外。 */
#include "handshake.h"   /* 必须是第一个 include */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

static uint32_t salt;

/* 行权重：一条故意写得较长的整数依赖链。只取决于 i（和本次运行的 salt）。 */
static int32_t weight(int i)
{
    uint32_t x = (uint32_t)i ^ salt;
    for (int t = 0; t < 12; t++) {
        x ^= x >> 15;
        x *= 0x2c1b3c6du;
        x ^= x >> 12;
    }
    return (int32_t)(x & 1023);
}

int main(int argc, char **argv)
{
    if (argc != 4) return 2;
    long n = atol(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    if (n < 1 || n * n > (1L << 26) || st == 0) return 2;

    uint8_t *a = malloc((size_t)n * n);
    int32_t *b = malloc((size_t)n * sizeof(int32_t));
    if (!a || !b) return 2;
    salt = (uint32_t)rnd64();
    for (long i = 0; i < n * n; i++) a[i] = (uint8_t)(rnd64() >> 56);
    for (long j = 0; j < n; j++) b[j] = (int32_t)(rnd64() % 1024);

    if (handshake() != 0) return 2;

    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 3; }
    double (*fn)(const uint8_t *, const int32_t *, int, int, weight_fn) =
        (double (*)(const uint8_t *, const int32_t *, int, int, weight_fn))dlsym(lib, "run_kernel");
    if (!fn) { fprintf(stderr, "dlsym run_kernel: %s\n", dlerror()); return 3; }
    double r = fn(a, b, (int)n, (int)n, weight);
    result_header(sizeof r);
    write_all(&r, sizeof r);
    return 0;
}
