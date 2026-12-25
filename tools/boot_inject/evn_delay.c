/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS - boot fault injection on the EMULATOR (not part of the
 * operating system): make the emulator's main loop learn of a scheduled
 * bottom half late, WITHOUT slowing the virtual CPU.
 *
 * Promoted to tools/ in WP-11b-fix3 (KI-WP11B-34); it was written for
 * WP-11b-fix2 as a local aid and produced the evidence in
 * evidence/wp-11b-fix2/boot/injection/.  The source is unchanged except
 * for this header; see README.md next to it.
 *
 * QEMU wakes its main loop through an eventfd (aio_notify ->
 * event_notifier_set -> an 8-byte write done by the thread that scheduled
 * the bottom half, i.e. the vCPU thread).  This shim forwards every such
 * write only after EVN_DELAY_US (default 300) microseconds: a helper
 * thread writes it at its deadline, the calling thread returns at once.
 * A software reset of an IDE channel is applied in a bottom half of the
 * main loop, so it stays pending for at least that long while the guest
 * goes on running.  That is the state of a host that wakes the emulator's
 * main loop thread late.
 *
 * preload with LD_PRELOAD; prints one line (count of delayed writes) to
 * stderr when the process exits.  Own code; nothing is taken from QEMU.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <sys/uio.h>

#define QUEUE_MAX 256

static ssize_t (*real_write)(int, const void *, size_t);
static ssize_t (*real_writev)(int, const struct iovec *, int);
static dev_t ev_dev;
static ino_t ev_ino;
static int ev_state = -1;              /* -1 unknown, 0 no eventfd support, 1 known */
static long delayed;
static long dropped;
static long delay_us_v = -1;

static struct { int fd; int64_t value; long long deadline_us; } queue[QUEUE_MAX];
static int q_len;
static pthread_mutex_t q_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t q_cond;          /* CLOCK_MONOTONIC, set in start_thread */
static pthread_t helper;
static pthread_once_t once = PTHREAD_ONCE_INIT;

static long long now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
}

static long delay_us(void)
{
    if (delay_us_v < 0) {
        const char *s = getenv("EVN_DELAY_US");
        delay_us_v = s ? atol(s) : 300;
    }
    return delay_us_v;
}

static int is_eventfd(int fd, size_t count)
{
    struct stat st;
    if (count != sizeof(int64_t))
        return 0;
    if (ev_state < 0) {
        int p = eventfd(0, EFD_CLOEXEC);
        ev_state = 0;
        if (p >= 0) {
            if (fstat(p, &st) == 0) {
                ev_dev = st.st_dev;
                ev_ino = st.st_ino;
                ev_state = 1;
            }
            close(p);
        }
    }
    if (!ev_state || fstat(fd, &st) != 0)
        return 0;
    return st.st_dev == ev_dev && st.st_ino == ev_ino;
}

/* the helper: writes every queued eventfd value at its deadline, in
 * deadline order (a queue that overflows is counted and reported) */
static void *queue_thread(void *arg)
{
    (void)arg;
    int64_t v;
    pthread_mutex_lock(&q_mtx);
    for (;;) {
        long long now = now_us();
        long long earliest = 0;
        for (int i = 0; i < q_len; i++)
            if (!earliest || queue[i].deadline_us < earliest)
                earliest = queue[i].deadline_us;
        if (!q_len) {
            pthread_cond_wait(&q_cond, &q_mtx);
            continue;
        }
        if (earliest > now) {
            struct timespec ts;
            ts.tv_sec = earliest / 1000000LL;
            ts.tv_nsec = (earliest % 1000000LL) * 1000LL;
            pthread_cond_timedwait(&q_cond, &q_mtx, &ts);
            continue;
        }
        /* the earliest due item first */
        int k = 0;
        for (int i = 1; i < q_len; i++)
            if (queue[i].deadline_us < queue[k].deadline_us)
                k = i;
        int fd = queue[k].fd;
        v = queue[k].value;
        queue[k] = queue[--q_len];
        pthread_mutex_unlock(&q_mtx);
        delayed++;
        (void)!real_write(fd, &v, sizeof(v));
        pthread_mutex_lock(&q_mtx);
    }
    return NULL;
}

static void start_thread(void)
{
    pthread_condattr_t attr;
    int rc;

    if (pthread_condattr_init(&attr) == 0) {
        (void)pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
        rc = pthread_cond_init(&q_cond, &attr);
        pthread_condattr_destroy(&attr);
    } else {
        rc = pthread_cond_init(&q_cond, NULL);
    }
    if (rc != 0)
        return;
    if (pthread_create(&helper, NULL, queue_thread, NULL) == 0)
        pthread_detach(helper);
}

static void queue_later(int fd, int64_t value)
{
    pthread_mutex_lock(&q_mtx);
    if (q_len < QUEUE_MAX) {
        queue[q_len].fd = fd;
        queue[q_len].value = value;
        queue[q_len].deadline_us = now_us() + delay_us();
        q_len++;
    } else {
        dropped++;
    }
    pthread_cond_signal(&q_cond);
    pthread_mutex_unlock(&q_mtx);
}

ssize_t write(int fd, const void *buf, size_t count)
{
    if (!real_write)
        real_write = dlsym(RTLD_NEXT, "write");
    if (is_eventfd(fd, count)) {
        int64_t v;
        memcpy(&v, buf, sizeof(v));
        pthread_once(&once, start_thread);
        queue_later(fd, v);
        return (ssize_t)count;
    }
    return real_write(fd, buf, count);
}

ssize_t writev(int fd, const struct iovec *iov, int iovcnt)
{
    if (!real_writev)
        real_writev = dlsym(RTLD_NEXT, "writev");
    size_t n = 0, off = 0;
    int64_t v = 0;
    for (int i = 0; i < iovcnt; i++)
        n += iov[i].iov_len;
    if (!is_eventfd(fd, n))
        return real_writev(fd, iov, iovcnt);
    for (int i = 0; i < iovcnt && off < sizeof(v); i++)
        for (size_t j = 0; j < iov[i].iov_len && off < sizeof(v); j++)
            ((unsigned char *)&v)[off++] = ((const unsigned char *)iov[i].iov_base)[j];
    pthread_once(&once, start_thread);
    queue_later(fd, v);
    return (ssize_t)n;
}

__attribute__((destructor)) static void report(void)
{
    char b[200];
    int n = snprintf(b, sizeof(b), "evn-delay: %ld eventfd writes forwarded late by %ld us (%ld dropped: queue full)\n",
                    delayed, delay_us(), dropped);
    if (n > 0)
        syscall(SYS_write, 2, b, (size_t)n);
}
