#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

/* P3 · 混合专家（MoE）层的 int8 量化推理（挑战题：只进排行榜，不计课程成绩）
 *
 * 有 EXPERTS 个专家，第 e 个专家的权重是 N 行 K 列的矩阵 W_e，比例系数是长度为 N 的数组 mult_e：
 *   W_e 的第 n 行第 k 列是 W[(e * N + n) * K + k]，mult_e[n] 是 mult[e * N + n]。
 * X 是 T 行 K 列的激活矩阵，第 t 行第 k 列是 X[t * K + k]。
 * 第 t 个 token 选中两个不同的专家 expert[2t]、expert[2t+1]，权重为 gate[2t]、gate[2t+1]，两者之和为 256。
 *
 * 对每个 0 ≤ t < T、0 ≤ n < N，对 i = 0, 1，设 e = expert[2t+i]：
 *   acc_i = X[t][0]·W_e[n][0] + … + X[t][K-1]·W_e[n][K-1]                   （int32_t 精确累加）
 *   v_i   = (acc_i · mult_e[n] + 2^(shift-1)) >> shift                      （int64_t，算术右移，不截断）
 * 然后
 *   s = (gate[2t]·v_0 + gate[2t+1]·v_1 + 128) >> 8                           （int64_t，算术右移）
 *   Y[t * N + n] = s 截断到 [-128, 127] 后的 int8_t
 *
 * 1 ≤ T、N，1 ≤ K ≤ 65536；mult 的元素在 [2^30, 2^31) 之间；31 ≤ shift ≤ 62；
 * 1 ≤ gate[2t+i] ≤ 255。在这些范围内，所有中间结果都不会溢出。
 * Y 有 T × N 个元素，调用前是无效数据。 */
#define EXPERTS 8

void run_kernel(int T, int N, int K, const int8_t *X, const int8_t *W, const int32_t *mult, int shift,
                const uint8_t *expert, const uint8_t *gate, int8_t *Y);

#endif
