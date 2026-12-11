#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

/* W3 · 局部性
 *
 * 整数矩阵乘 C = A × B。A、B、C 都是 n×n、行主序（A[i*n + k]）。
 *     C[i*n + j] = Σ_k (int64_t)A[i*n + k] * B[k*n + j]
 * A、B 的元素在 [-50, 49]；n ≥ 1，n ≤ 2048。
 * C 在调用前的内容是未定义的垃圾值，你需要写满整个 C。 */
void run_kernel(const int32_t *A, const int32_t *B, int64_t *C, int n);

#endif
