/* 评测驱动共用的"就绪 / 开始"握手（可信代码，学生不可修改）。
 *
 * 评测机的 CPU 频率由 BIOS 管理：空闲的核会降到约 0.8 GHz，被唤醒后要过
 * 7–14 ms 才回到 1.9 GHz。如果不处理，用多线程的提交会把这段升频时间算进
 * 自己的成绩。所以在等"开始"信号的时候，让进程能用的每个核都在跑：
 * 主线程忙等读 stdin，其余每个核一个线程做整数运算。收到 'G' 后先停下
 * 这些线程，再回到驱动去加载学生代码，此时所有核都已经是满频。
 *
 * 握手完成后，学生代码创建的每个线程都会绑定到一个核上（见下面的
 * pthread_create）。
 *
 * 用法：必须是驱动的第一个 #include（它要先定义 _GNU_SOURCE）；
 * 输入生成完以后调用 handshake()，返回 0 表示收到了 'G'。 */
#ifndef HANDSHAKE_H
#define HANDSHAKE_H

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define WARM_MIN_NS (40L * 1000 * 1000)   /* 至少预热这么久才报告就绪，盖过最长的升频时间 */
#define WARM_MAX_THREADS 63

static atomic_int warm_stop;

static void *warm_spin(void *arg)
{
    (void)arg;
    volatile uint64_t x = 0;
    while (!atomic_load_explicit(&warm_stop, memory_order_relaxed))
        for (int i = 0; i < 4096; i++) x += (uint64_t)i * i;
    return 0;
}

static int64_t warm_now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int warm_cpu_count(void)
{
#ifdef __linux__
    cpu_set_t set;
    if (sched_getaffinity(0, sizeof set, &set) == 0) return CPU_COUNT(&set);
#endif
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? (int)n : 1;
}

#ifdef __linux__
/* 线程放置。Linux 创建线程时，有时会把新线程放在已经有线程在跑的核上，
 * 过十几毫秒才迁走。几十毫秒的多线程测量里，这会让同一份代码的耗时在两档
 * 之间随机跳动。所以驱动替换了 pthread_create（可执行文件里的定义优先于
 * 学生 .so 和 libgomp 引用的版本）：握手之后，
 *   - 第一次创建线程的线程，固定在它当时所在的核上；
 *   - 新线程固定在新线程最少的核上，相同时从创建者的下一个核开始找，
 *     创建者自己的核排在最后；线程结束后它占的位置就空出来。
 * 创建者不计入占用，因为看不出它接下来是自己也干活，还是只等着 join。
 * 两种写法都能做到一个核一个线程：4 核上分出 3 个线程、自己也干一份，
 * 新线程会避开创建者的核；分出 4 个线程然后 join，第 4 个线程用创建者的核。
 * 学生代码之后自己调用 pthread_setaffinity_np 会覆盖这里的设置。 */
static atomic_int place_on;
static int place_cpus[CPU_SETSIZE], place_count;   /* 握手时可用的核 */
static int place_load[CPU_SETSIZE];                /* 每个核上活着的已放置线程数 */
static pthread_mutex_t place_lock = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local int place_slot = -1;          /* 本线程所在核在 place_cpus 里的下标 */

typedef int (*place_create_fn)(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);

struct place_start {
    void *(*start)(void *);
    void *arg;
    int slot;
};

static void place_leave(void *slot)
{
    pthread_mutex_lock(&place_lock);
    place_load[*(int *)slot]--;
    pthread_mutex_unlock(&place_lock);
}

static int place_pin(pthread_t thread, int slot)
{
    cpu_set_t one;
    CPU_ZERO(&one);
    CPU_SET(place_cpus[slot], &one);
    return pthread_setaffinity_np(thread, sizeof one, &one);
}

static void *place_trampoline(void *p)
{
    struct place_start s = *(struct place_start *)p;
    free(p);
    place_slot = s.slot;
    void *ret;
    /* pthread_exit 和取消也要把位置让出来 */
    pthread_cleanup_push(place_leave, &s.slot);
    ret = s.start(s.arg);
    pthread_cleanup_pop(1);
    return ret;
}

int pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg)
{
    static place_create_fn real;
    if (!real) real = (place_create_fn)dlsym(RTLD_NEXT, "pthread_create");
    if (!atomic_load(&place_on) || place_count <= 1) return real(thread, attr, start, arg);

    struct place_start *s = malloc(sizeof *s);
    if (!s) return EAGAIN;
    pthread_mutex_lock(&place_lock);
    if (place_slot < 0) {
        int cpu = sched_getcpu(), home = 0;
        for (int i = 0; i < place_count; i++)
            if (place_cpus[i] == cpu) home = i;
        if (place_pin(pthread_self(), home) != 0) abort();
        place_slot = home;
    }
    int best = -1;
    for (int k = 1; k <= place_count; k++) {
        int i = (place_slot + k) % place_count;
        if (best < 0 || place_load[i] < place_load[best]) best = i;
    }
    place_load[best]++;
    pthread_mutex_unlock(&place_lock);

    *s = (struct place_start){start, arg, best};
    int rc = real(thread, attr, place_trampoline, s);
    if (rc != 0) {
        free(s);
        int slot = best;
        place_leave(&slot);
        return rc;
    }
    /* 由创建者来绑：新线程继承了创建者只含一个核的掩码，要是等它自己绑，
     * 它得先在创建者的核上排队。只会因为新线程已经结束而失败（ESRCH）。 */
    place_pin(*thread, best);
    return rc;
}
#endif

static int handshake(void)
{
    pthread_t threads[WARM_MAX_THREADS];
    int n = warm_cpu_count() - 1;          /* 主线程自己占一个核 */
    if (n > WARM_MAX_THREADS) n = WARM_MAX_THREADS;
    for (int i = 0; i < n; i++)
        if (pthread_create(&threads[i], 0, warm_spin, 0) != 0) return -1;
    int started = n;

    int64_t until = warm_now_ns() + WARM_MIN_NS;
    while (warm_now_ns() < until) {}

    int flags = fcntl(STDIN_FILENO, F_GETFL);
    if (flags < 0 || fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) != 0) return -1;
    const char ready = 'R';
    if (write(STDOUT_FILENO, &ready, 1) != 1) return -1;
    char go = 0;
    int ok = -1;
    for (;;) {
        ssize_t r = read(STDIN_FILENO, &go, 1);
        if (r == 1) { ok = go == 'G' ? 0 : -1; break; }
        if (r == 0 || (errno != EAGAIN && errno != EINTR)) break;
    }

    atomic_store(&warm_stop, 1);
    for (int i = 0; i < started; i++) pthread_join(threads[i], 0);
#ifdef __linux__
    cpu_set_t allowed;
    if (sched_getaffinity(0, sizeof allowed, &allowed) != 0) return -1;
    for (int c = 0; c < CPU_SETSIZE; c++)
        if (CPU_ISSET(c, &allowed)) place_cpus[place_count++] = c;
    atomic_store(&place_on, 1);
#endif
    return ok;
}

/* 结果用一个帧发回：8 字节小端长度，紧跟着这么多字节的内容。评测器读完整个帧就停表，
 * 之后进程退出、内核回收几十上百 MB 输入所花的几毫秒不算进成绩。
 * 调用 result_header(len) 之后，驱动必须恰好再写出 len 字节。 */
static void result_header(uint64_t len)
{
    const char *p = (const char *)&len;
    size_t left = sizeof len;
    while (left > 0) {
        ssize_t n = write(STDOUT_FILENO, p, left);
        if (n <= 0) _exit(2);
        p += n;
        left -= (size_t)n;
    }
}

#endif
