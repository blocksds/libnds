// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

// Partial work-in-progress implementation of pthread.h

#ifndef LIBNDS_PTHREAD_H__
#define LIBNDS_PTHREAD_H__

#include <stddef.h>
#include <stdint.h>

#include <nds/cothread.h>

// https://man7.org/linux/man-pages/man7/sched.7.html
// https://www.man7.org/linux/man-pages/man0/pthread.h.0p.html

#define PTHREAD_STACK_MIN           (512)

#define PTHREAD_CREATE_DETACHED     1
#define PTHREAD_CREATE_JOINABLE     2

#define PTHREAD_INHERIT_SCHED       5
#define PTHREAD_EXPLICIT_SCHED      6

#define PTHREAD_SCOPE_SYSTEM        10
#define PTHREAD_SCOPE_PROCESS       11

#define PTHREAD_PROCESS_SHARED      15
#define PTHREAD_PROCESS_PRIVATE     16

// =============================================================================

typedef struct
{
    size_t stack_size;  // Private: Thread stack size
    bool detached;      // Private: true if the thread is detached
}
pthread_attr_t;

struct sched_param
{
    int sched_priority; // Scheduling priority
};

int pthread_attr_init(pthread_attr_t *attr);
int pthread_attr_destroy(pthread_attr_t *attr);
int pthread_attr_setscope(pthread_attr_t *attr, int scope);
int pthread_attr_getscope(const pthread_attr_t *restrict attr,
                          int *restrict scope);
int pthread_attr_setguardsize(pthread_attr_t *attr, size_t guardsize);
int pthread_attr_getguardsize(const pthread_attr_t *restrict attr,
                              size_t *restrict guardsize);
int pthread_attr_setdetachstate(pthread_attr_t *attr, int detachstate);
int pthread_attr_getdetachstate(const pthread_attr_t *attr, int *detachstate);
__attribute__((deprecated))
int pthread_attr_setstackaddr(pthread_attr_t *attr, void *stackaddr);
__attribute__((deprecated))
int pthread_attr_getstackaddr(const pthread_attr_t *restrict attr,
                              void **restrict stackaddr);
int pthread_attr_setstacksize(pthread_attr_t *attr, size_t stacksize);
int pthread_attr_getstacksize(const pthread_attr_t *restrict attr,
                              size_t *restrict stacksize);
int pthread_attr_setstack(pthread_attr_t *attr,
                          void *stackaddr, size_t stacksize);
int pthread_attr_getstack(const pthread_attr_t *restrict attr,
                          void **restrict stackaddr, size_t *restrict stacksize);
int pthread_attr_setinheritsched(pthread_attr_t *attr, int inheritsched);
int pthread_attr_getinheritsched(const pthread_attr_t *restrict attr,
                                 int *restrict inheritsched);
int pthread_attr_setschedparam(pthread_attr_t *restrict attr,
                               const struct sched_param *restrict param);
int pthread_attr_getschedparam(const pthread_attr_t *restrict attr,
                               struct sched_param *restrict param);
int pthread_attr_setschedpolicy(pthread_attr_t *attr, int policy);
int pthread_attr_getschedpolicy(const pthread_attr_t *restrict attr,
                                int *restrict policy);

// =============================================================================

typedef cothread_t pthread_t;

int pthread_create(pthread_t *restrict thread, const pthread_attr_t *restrict attr,
                   void *(*start_routine)(void*), void *restrict arg);
pthread_t pthread_self(void);
int pthread_detach(pthread_t thread);
int pthread_equal(pthread_t t1, pthread_t t2);
__attribute__((deprecated)) int pthread_yield(void);
__attribute__((noreturn)) void pthread_exit(void *retval);
int pthread_join(pthread_t thread, void **retval);
int pthread_atfork(void (*prepare)(void), void (*parent)(void),
                   void (*child)(void));
int pthread_getconcurrency(void);
int pthread_setconcurrency(int new_level);

// =============================================================================

typedef struct
{
    comutex_t mutex;
    cothread_t owner;
}
pthread_spinlock_t;

int pthread_spin_init(pthread_spinlock_t *lock, int pshared);
int pthread_spin_destroy(pthread_spinlock_t *lock);
int pthread_spin_lock(pthread_spinlock_t *lock);
int pthread_spin_trylock(pthread_spinlock_t *lock);
int pthread_spin_unlock(pthread_spinlock_t *lock);

#endif // LIBNDS_PTHREAD_H__
