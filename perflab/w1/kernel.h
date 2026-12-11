#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

/* W1 · 编译优化
 *
 * a 是 n 行 m 列的矩阵（行主序，a[i*m + j]），每个元素在 [0, 255]。
 * b 有 m 个元素，每个在 [0, 1023]。
 * w(i) 是评测驱动提供的"行权重"函数：结果在 [0, 1023]，只取决于 i，
 * 没有副作用，但每次调用都比较贵。
 *
 * 返回所有 v(i, j) = a[i*m + j] * w(i) + b[j] 的总和，按下面的方式算：
 *     double total = 0;
 *     依次对每个 i、每个 j：total += (double)v(i, j);
 * n, m ≥ 1，n * m ≤ 2^26。 */
typedef int32_t (*weight_fn)(int i);
double run_kernel(const uint8_t *a, const int32_t *b, int n, int m, weight_fn w);

#endif
