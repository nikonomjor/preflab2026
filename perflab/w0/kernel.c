#include "kernel.h"

/* 上一届的同学交上来的版本：手动展开 4 路"让它更快"。
 * 本地随手试了几个数没问题，交上去却判错了。 */
int64_t run_kernel(const int32_t *a, int n)
{
    int64_t sum = 0;
    for (int i = 0; i < n; i += 4)
        sum += a[i] * a[i] + a[i + 1] * a[i + 1] + a[i + 2] * a[i + 2] + a[i + 3] * a[i + 3];
    return sum;
}
