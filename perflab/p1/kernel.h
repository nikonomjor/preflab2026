#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

#define TILE   32   /* 分块统计的块边长 */
#define EDGE_T 64   /* 梯度幅值 >= EDGE_T 的像素是候选边缘 */

/* 边缘检测（简化版 Canny）。img: W*H 灰度图，行主序。
 *
 * 1. 5x5 高斯模糊：权重 [1 4 6 4 1]^T x [1 4 6 4 1]，b = (sum + 128) >> 8，
 *    图像外的像素取最近的边界像素。
 * 2. Sobel：在 b 上算 gx、gy（边界同样取最近像素），s = gx*gx + gy*gy，
 *    m = floor(sqrt(s))。
 * 3. 直方图：hist[min(m, 255)] 计数（所有像素）。
 * 4. 非极大值抑制：s >= EDGE_T*EDGE_T 的像素是候选。按梯度方向取两个邻居 A、B：
 *      ax = |gx|, ay = |gy|
 *      12*ay <= 5*ax                  水平：A = (x-1, y),   B = (x+1, y)
 *      否则 12*ax <= 5*ay              垂直：A = (x, y-1),   B = (x, y+1)
 *      否则 gx 与 gy 同号              对角：A = (x-1, y-1), B = (x+1, y+1)
 *      否则                           反对角：A = (x+1, y-1), B = (x-1, y+1)
 *    邻居在图像外时它的 s 视为 0。候选保留当且仅当 s > s(A) 且 s >= s(B)。
 * 5. tiles：图像按 32x32 切块（最右/最下一行块可能不满），统计每块中保留下来的像素数。
 *
 * hist 与 tiles 必须完整写出（调用前是垃圾值）。kernel_base.c 是正式定义。 */
void run_kernel(const uint8_t *img, int W, int H, uint32_t hist[256], uint32_t *tiles);

#endif
