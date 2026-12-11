/* P2 评测驱动（可信，学生不可修改）。
 *
 * 用法: harness <kernel.so> <n> <seed> <style>     事实表 n 行
 *   style 0 = 倾斜：客户表 n/8 行，少数热门客户占了大部分订单
 *   style 1 = 均匀：客户表 n/8 行，每个客户被下单的概率一样
 *   style 2 = 大客户表：客户表 n/2 行，均匀
 * 客户键是互不相同的随机 32 位数，和行号没有关系。
 *
 * 协议与 P1 相同：生成输入 → 写 'R' → 等 'G' → 才 dlopen 学生代码并调用
 * run_query → 把 revenue 与 count 的原始字节写到 stdout。计时在进程外。 */
#include "handshake.h"   /* 必须是第一个 include */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "kernel.h"

typedef void (*query_fn)(const FactTable *, const CustomerTable *,
                         int64_t[NATIONS][YEARS], int64_t[NATIONS][YEARS]);

static uint64_t st;
static uint64_t rnd64(void) { st ^= st << 13; st ^= st >> 7; st ^= st << 17; return st; }
static uint32_t rnd(void) { return (uint32_t)(rnd64() >> 32); }
static double unit(void) { return (rnd64() >> 11) * (1.0 / 9007199254740992.0); }


static uint64_t gcd(uint64_t a, uint64_t b)
{
    while (b) { uint64_t t = a % b; a = b; b = t; }
    return a;
}

static void *must_alloc(size_t bytes)
{
    void *p = malloc(bytes ? bytes : 1);
    if (!p) exit(2);
    return p;
}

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
    if (argc != 5) return 2;
    const char *kernel_path = argv[1];
    int64_t n = atoll(argv[2]);
    st = strtoull(argv[3], NULL, 10);
    int style = atoi(argv[4]);
    if (n < 1 || n > (1LL << 26) || st == 0 || style < 0 || style > 2) return 2;
    int64_t nc = style == 2 ? n / 2 : n / 8;
    if (nc < 1) nc = 1;

    uint32_t *ckey = must_alloc(nc * sizeof(uint32_t));
    uint8_t *nation = must_alloc(nc), *segment = must_alloc(nc);
    /* Distinct random keys. They must not be a function of the row number:
     * any formula the harness used could be inverted into a perfect hash. */
    uint64_t cap = 2;
    while (cap < 2 * (uint64_t)nc) cap <<= 1;
    uint32_t *seen = calloc(cap, sizeof(uint32_t));    /* stores key + 1; 0 = empty */
    if (!seen) exit(2);
    for (int64_t i = 0; i < nc; i++) {
        for (;;) {
            uint32_t k = rnd();
            if (k == UINT32_MAX) continue;
            uint64_t h = ((uint64_t)k * 0x9e3779b97f4a7c15ull) >> 1;
            uint64_t b = h & (cap - 1);
            while (seen[b] && seen[b] != k + 1) b = (b + 1) & (cap - 1);
            if (seen[b]) continue;                     /* duplicate: draw again */
            seen[b] = k + 1;
            ckey[i] = k;
            break;
        }
        nation[i] = (uint8_t)(rnd() % NATIONS);
        segment[i] = (uint8_t)(rnd() % 5);
    }
    free(seen);

    /* Style 0: skewed popularity, rank r = floor(nc * u^3) favours small
     * ranks; a stride coprime with nc maps ranks onto customers.
     * Styles 1, 2: every customer equally likely. */
    uint64_t stride = 1 + rnd64() % (uint64_t)nc;
    while (gcd(stride, (uint64_t)nc) != 1) stride++;   /* bijection on ranks */
    uint32_t *fkey = must_alloc(n * sizeof(uint32_t));
    uint32_t *date = must_alloc(n * sizeof(uint32_t));
    uint8_t *qty = must_alloc(n), *disc = must_alloc(n);
    uint32_t *price = must_alloc(n * sizeof(uint32_t));
    for (int64_t i = 0; i < n; i++) {
        double u = unit();
        uint64_t rank = (uint64_t)(nc * (style == 0 ? u * u * u : u));
        if (rank >= (uint64_t)nc) rank = nc - 1;
        fkey[i] = ckey[(rank * stride) % (uint64_t)nc];
        date[i] = rnd() % 2557;
        qty[i] = (uint8_t)(1 + rnd() % 50);
        price[i] = 100 + rnd() % 1000000;
        disc[i] = (uint8_t)(rnd() % 11);
    }

    FactTable fact = {n, fkey, date, qty, price, disc};
    CustomerTable cust = {nc, ckey, nation, segment};
    int64_t revenue[NATIONS][YEARS], count[NATIONS][YEARS];
    memset(revenue, 0xa5, sizeof revenue);
    memset(count, 0xa5, sizeof count);

    if (handshake() != 0) return 2;

    void *lib = dlopen(kernel_path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return 3;
    }
    query_fn run_query_fn = (query_fn)dlsym(lib, "run_query");
    if (!run_query_fn) {
        fprintf(stderr, "dlsym run_query: %s\n", dlerror());
        return 3;
    }
    run_query_fn(&fact, &cust, revenue, count);

    result_header(sizeof revenue + sizeof count);
    write_all(revenue, sizeof revenue);
    write_all(count, sizeof count);
    return 0;
}
