#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

/* W0 · 定位
 *
 * run_kernel 返回平方和 a[0]² + a[1]² + … + a[n-1]²。
 *   n ≥ 1；每个 a[i] 都在 [-50000, 50000] 之间。
 *   数组 a 恰好有 n 个元素，a[n-1] 后面紧挨着一块不可访问的内存。 */
int64_t run_kernel(const int32_t *a, int n);

#endif
