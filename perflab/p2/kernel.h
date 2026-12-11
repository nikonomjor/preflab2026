#ifndef KERNEL_H
#define KERNEL_H
#include <stdint.h>

#define NATIONS 25
#define YEARS 7          /* 1992..1998 */
#define FIRST_YEAR 1992

/* 事实表（列存，n_fact 行） */
typedef struct {
    int64_t n;
    const uint32_t *cust_key;  /* 客户键，一定能在客户表里找到 */
    const uint32_t *date;      /* 自 1992-01-01 起的天数，范围 [0, 2557)，即 1992..1998 共 7 年 */
    const uint8_t *quantity;   /* 1..50 */
    const uint32_t *price;     /* 单价（分） */
    const uint8_t *discount;   /* 0..10（百分比） */
} FactTable;

/* 客户维表（列存，n_cust 行，key 互不相同） */
typedef struct {
    int64_t n;
    const uint32_t *key;
    const uint8_t *nation;     /* 0..24 */
    const uint8_t *segment;    /* 0..4 */
} CustomerTable;

/* 查询：
 *   SELECT c.nation, year(f.date),
 *          SUM(f.price * (100 - f.discount)), COUNT(*)
 *   FROM fact f JOIN customer c ON f.cust_key = c.key
 *   WHERE c.segment = 1 AND f.quantity < 25
 *   GROUP BY c.nation, year(f.date)
 * year(d) 按公历计算（含闰年），1992-01-01 为第 0 天。
 * 结果写入 revenue[nation][year - FIRST_YEAR] 与 count[...]；必须完整写出（调用前是垃圾值）。 */
void run_query(const FactTable *fact, const CustomerTable *cust,
               int64_t revenue[NATIONS][YEARS], int64_t count[NATIONS][YEARS]);

#endif
