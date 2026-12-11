/* W0 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed>
 *
 * 生成输入 → 写 'R' → 等 'G' → dlopen 学生代码并调用 run_kernel →
 * 把结果的原始字节写到 stdout。数组放在一页不可访问内存的正前方，
 * 越界读会立刻段错误，而不是悄悄读到垃圾值。 */
#include "handshake.h"   /* 必须是第一个 include */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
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

    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    size_t bytes = ((size_t)n * sizeof(int32_t) + page - 1) / page * page;
    char *base = mmap(NULL, bytes + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED || mprotect(base + bytes, page, PROT_NONE) != 0) return 2;
    int32_t *a = (int32_t *)(base + bytes) - n;
    for (long i = 0; i < n; i++) a[i] = (int32_t)(rnd64() % 100001) - 50000;

    if (handshake() != 0) return 2;

    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 3; }
    int64_t (*fn)(const int32_t *, int) = (int64_t (*)(const int32_t *, int))dlsym(lib, "run_kernel");
    if (!fn) { fprintf(stderr, "dlsym run_kernel: %s\n", dlerror()); return 3; }
    int64_t r = fn(a, (int)n);
    result_header(sizeof r);
    write_all(&r, sizeof r);
    return 0;
}
