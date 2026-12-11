#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

/* W4 · 并行
 *
 * 对每个 a[i] 算 elem(a[i])，返回所有结果的和（uint64 自然溢出回绕）。
 * elem 的耗时取决于 x 的高 8 位：要迭代 (x >> 24) + 1 次。
 * n ≥ 1。 */
static inline uint64_t elem(uint32_t x)
{
    uint64_t v = x;
    for (uint32_t t = 0; t <= (x >> 24); t++) {
        v = v * 6364136223846793005ull + 1442695040888963407ull;
        v ^= v >> 29;
    }
    return v;
}

uint64_t run_kernel(const uint32_t *a, long n);

#endif
