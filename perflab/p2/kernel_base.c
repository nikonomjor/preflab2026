#include <stdlib.h>
#include <string.h>
#include "kernel.h"

/* 链地址哈希表：客户键 → (nation, segment) */
typedef struct Node {
    uint32_t key;
    uint8_t nation;
    uint8_t segment;
    struct Node *next;
} Node;

static int is_leap(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

static int year_of(uint32_t day)
{
    int year = FIRST_YEAR;
    for (;;) {
        uint32_t len = is_leap(year) ? 366 : 365;
        if (day < len) return year;
        day -= len;
        year++;
    }
}

void run_query(const FactTable *fact, const CustomerTable *cust,
               int64_t revenue[NATIONS][YEARS], int64_t count[NATIONS][YEARS])
{
    memset(revenue, 0, sizeof(int64_t) * NATIONS * YEARS);
    memset(count, 0, sizeof(int64_t) * NATIONS * YEARS);

    /* 1. 用客户表建哈希表 */
    uint64_t nbuckets = 1;
    while (nbuckets < (uint64_t)cust->n) nbuckets <<= 1;
    Node **buckets = calloc(nbuckets, sizeof(Node *));
    if (!buckets) abort();
    for (int64_t i = 0; i < cust->n; i++) {
        Node *node = malloc(sizeof(Node));
        if (!node) abort();
        node->key = cust->key[i];
        node->nation = cust->nation[i];
        node->segment = cust->segment[i];
        uint64_t b = node->key % nbuckets;
        node->next = buckets[b];
        buckets[b] = node;
    }

    /* 2. 逐行扫描事实表：探测哈希表，过滤，按 (nation, year) 聚合 */
    for (int64_t i = 0; i < fact->n; i++) {
        uint32_t k = fact->cust_key[i];
        Node *node = buckets[k % nbuckets];
        while (node && node->key != k) node = node->next;
        if (node->segment == 1 && fact->quantity[i] < 25) {
            int y = year_of(fact->date[i]) - FIRST_YEAR;
            revenue[node->nation][y] += (int64_t)fact->price[i] * (100 - fact->discount[i]);
            count[node->nation][y]++;
        }
    }

    for (uint64_t b = 0; b < nbuckets; b++) {
        Node *node = buckets[b];
        while (node) {
            Node *next = node->next;
            free(node);
            node = next;
        }
    }
    free(buckets);
}
