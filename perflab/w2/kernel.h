#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

/* W2 · 分支
 *
 * 把 a[0..n) 中所有大于 0 的元素按原来的顺序紧凑地写到 out[0..k)，返回 k。
 * out 有 n 个元素的空间；out[k..n) 的内容不检查，可以随便写。
 * n ≥ 1，a 与 out 不重叠。 */
long run_kernel(const int32_t *a, long n, int32_t *out);

#endif
