/* W3 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed>
 *
 * 生成输入 → 写 'R' → 等 'G' → dlopen 学生代码并调用 run_kernel →
 * 把 C 的校验值写到 stdout。C 在调用前填满随机垃圾值。 */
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

int main(int argc, char **argv)
{
    if (argc != 4) return 2;
    long n = atol(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    if (n < 1 || n > 2048 || st == 0) return 2;

    size_t nn = (size_t)n * n;
    int32_t *A = malloc(nn * sizeof(int32_t)), *B = malloc(nn * sizeof(int32_t));
    int64_t *C = malloc(nn * sizeof(int64_t));
    if (!A || !B || !C) return 2;
    for (size_t i = 0; i < nn; i++) A[i] = (int32_t)(rnd64() % 100) - 50;
    for (size_t i = 0; i < nn; i++) B[i] = (int32_t)(rnd64() % 100) - 50;
    for (size_t i = 0; i < nn; i++) C[i] = (int64_t)rnd64();

    if (handshake() != 0) return 2;

    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 3; }
    void (*fn)(const int32_t *, const int32_t *, int64_t *, int) =
        (void (*)(const int32_t *, const int32_t *, int64_t *, int))dlsym(lib, "run_kernel");
    if (!fn) { fprintf(stderr, "dlsym run_kernel: %s\n", dlerror()); return 3; }
    fn(A, B, C, (int)n);

    uint64_t h0 = 0, h1 = 0;
    for (size_t i = 0; i < nn; i++) {
        uint64_t v = (uint64_t)C[i];
        h0 += v * (2 * i + 1);
        h1 ^= (v + i) * 0x9e3779b97f4a7c15ull;
    }
    result_header(sizeof h0 + sizeof h1);
    write_all(&h0, sizeof h0);
    write_all(&h1, sizeof h1);
    return 0;
}
