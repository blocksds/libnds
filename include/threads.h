// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2024 Adrian "asie" Siekierka
// Copyright (C) 2026 Antonio Niño Díaz

#ifndef LIBNDS_THREADS_H__
#define LIBNDS_THREADS_H__

// Partial implementation of C11 threads.h.

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
// Using restrict causes build errors in C++, even with the C++ guards.
#define restrict
#endif

typedef uint32_t thrd_t;

enum
{
    thrd_success = 0,
    thrd_error = -1,
    thrd_timedout = -2,
    thrd_busy = -3,
    thrd_nomem = -4
};

typedef int (*thrd_start_t)(void*);

int thrd_create(thrd_t *thr, thrd_start_t func, void *arg);
int thrd_join(thrd_t thr, int *res);
thrd_t thrd_current(void);
int thrd_detach(thrd_t thr);
int thrd_equal(thrd_t thr0, thrd_t thr1);
void thrd_yield(void);
int thrd_sleep(const struct timespec *duration, struct timespec *remaining);
__attribute__((noreturn)) void thrd_exit(int res);

typedef uint64_t mtx_t;

enum
{
    mtx_plain = 0,
    mtx_recursive = 1,
    mtx_timed = 2
};

int mtx_init(mtx_t *mtx, int type);
void mtx_destroy(mtx_t *mtx);
int mtx_lock(mtx_t *mtx);
int mtx_trylock(mtx_t *mtx);
int mtx_timedlock(mtx_t *restrict mtx, const struct timespec *restrict ts);
int mtx_unlock(mtx_t *mtx);

#define ONCE_FLAG_INIT { 0 }

typedef uint8_t once_flag;

void call_once(once_flag *flag, void (*init_routine)(void));

typedef uint16_t cnd_t;

int cnd_init(cnd_t *cond);
void cnd_destroy(cnd_t *cond);
int cnd_signal(cnd_t *cond);
int cnd_broadcast(cnd_t *cond);
int cnd_timedwait(cnd_t * restrict cond, mtx_t * restrict mtx,
                  const struct timespec * restrict ts);
int cnd_wait(cnd_t *cond, mtx_t *mtx);

typedef uintptr_t tss_t;
typedef void (*tss_dtor_t)(void*);

#define TSS_DTOR_ITERATIONS 1

int tss_create(tss_t *key, tss_dtor_t dtor);
void tss_delete(tss_t key);
void *tss_get(tss_t key);
int tss_set(tss_t key, void *val);

#ifdef __cplusplus
}
#endif

#endif // LIBNDS_THREADS_H__
