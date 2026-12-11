#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

/* W5 · 并行算法
 *
 * 一个"字节流驱动的仿射递推"。c 是 n 个字节；ta、tb 各有 256 项，ta 的每一项都是奇数。
 * 所有运算都是 uint32 自然溢出回绕（mod 2^32）：
 *     y_{-1} = y0
 *     y_i    = ta[c[i]] * y_{i-1} + tb[c[i]]        i = 0, 1, …, n-1
 *
 * 每 STRIDE 个记录一次：out[k] = y_{(k+1)*STRIDE - 1}，k = 0 .. n/STRIDE - 1（向下取整）。
 * 返回 y_{n-1}。
 * n ≥ 1，各数组互不重叠。 */
#define STRIDE 1024
uint32_t run_kernel(const uint8_t *c, long n, const uint32_t ta[256], const uint32_t tb[256], uint32_t y0,
                    uint32_t *out);

#endif
