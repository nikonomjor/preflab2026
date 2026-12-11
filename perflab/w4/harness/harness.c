/* W4 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed> <style>
 *   style 0 = 均匀：每个元素的迭代次数随机，前后一样重
 *   style 1 = 前轻后重：迭代次数随下标线性增长，数组末尾的元素最贵
 *
 * 生成输入 → 写 'R' → 等 'G' → dlopen 学生代码并调用 run_kernel →
 * 把结果的原始字节写到 stdout。 */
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
    if (argc != 5) return 2;
    long n = atol(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    int style = atoi(argv[4]);
    if (n < 1 || n > (1L << 26) || st == 0 || style < 0 || style > 1) return 2;

    uint32_t *a = malloc((size_t)n * sizeof(uint32_t));
    if (!a) return 2;
    for (long i = 0; i < n; i++) {
        uint32_t r = (uint32_t)(rnd64() >> 32);
        uint32_t top = style == 0 ? r >> 24 : (uint32_t)((uint64_t)i * 256 / (uint64_t)n);
        a[i] = (top << 24) | (r & 0xffffffu);
    }

    if (handshake() != 0) return 2;

    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 3; }
    uint64_t (*fn)(const uint32_t *, long) = (uint64_t (*)(const uint32_t *, long))dlsym(lib, "run_kernel");
    if (!fn) { fprintf(stderr, "dlsym run_kernel: %s\n", dlerror()); return 3; }
    uint64_t r = fn(a, n);
    result_header(sizeof r);
    write_all(&r, sizeof r);
    return 0;
}
