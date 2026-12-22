// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>
#include <sched.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>

#include "common/pthread/types.h"

int pthread_create(pthread_t *restrict thread, const pthread_attr_t *restrict attr,
                   void *(*start_routine)(void*), void *restrict arg)
{
    size_t stack_size = 4 * 1024;
    uint32_t flags = 0;
    int8_t priority = 0;

    if (attr)
    {
        libnds_pthread_attr_t *internal_attr = (libnds_pthread_attr_t *)attr;

        stack_size = internal_attr->stack_size;
        if (internal_attr->detached)
            flags |= COTHREAD_DETACHED;

        priority = internal_attr->priority;
    }

    cothread_t id;

    id = cothread_create_priority((int (*)(void *))(uintptr_t)start_routine, arg,
                                  stack_size, priority, flags);
    if (id == -1)
    {
        errno = EAGAIN;
        return -1;
    }

    *thread = id;
    return 0;
}

pthread_t pthread_self(void)
{
    return cothread_get_current();
}

int pthread_detach(pthread_t thread)
{
    return cothread_detach(thread);
}

int pthread_equal(pthread_t t1, pthread_t t2)
{
    return t1 == t2;
}

__attribute__((deprecated))
int pthread_yield(void)
{
    cothread_yield();
    return 0;
}

__attribute__((noreturn))
void pthread_exit(void *retval)
{
    cothread_exit((int)retval);
}

int pthread_join(pthread_t thread, void **retval)
{
    if ((pthread_t)cothread_get_current() == thread)
    {
        errno = EDEADLK;
        return -1;
    }

    if (cothread_is_detached(thread))
    {
        errno = EINVAL;
        return -1;
    }

    while (!cothread_has_joined(thread))
        cothread_yield();

    if (retval)
    {
        int ret = cothread_get_exit_code(thread);
        *retval = (void *)ret;
    }

    if (cothread_delete(thread) != 0)
        libndsCrash(__func__);

    return 0;
}

int pthread_atfork(void (*prepare)(void), void (*parent)(void),
                   void (*child)(void))
{
    (void)prepare;
    (void)parent;
    (void)child;
    libndsCrash(__func__);
}

int pthread_getconcurrency(void)
{
    return 1;
}

int pthread_setconcurrency(int new_level)
{
    if (new_level < 0)
    {
        errno = EINVAL;
        return -1;
    }

    if (new_level > 1)
    {
        errno = EAGAIN;
        return -1;
    }

    return 0;
}

int pthread_getcpuclockid(pthread_t thread, clockid_t *clockid)
{
    (void)thread;

    if (clockid == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    *clockid = 0;
    return 0;
}

int pthread_getschedparam(pthread_t thread, int *restrict policy,
                          struct sched_param *restrict param)
{
    if (policy)
        *policy = SCHED_OTHER;

    if (param)
    {
        int prio = cothread_get_priority((cothread_t)thread);
        param->sched_priority = prio;
    }

    return 0;
}

int pthread_setschedparam(pthread_t thread, int policy,
                          const struct sched_param *param)
{
    if (policy != SCHED_OTHER)
    {
        errno = ENOTSUP;
        return -1;
    }

    if (param)
    {
        int prio = param->sched_priority;
        if ((prio > 127) || (prio < 0))
        {
            errno = EINVAL;
            return -1;
        }

        cothread_set_priority((cothread_t)thread, prio);
    }

    return 0;
}

int pthread_setschedprio(pthread_t thread, int prio)
{
    if ((prio > 127) || (prio < 0))
    {
        errno = EINVAL;
        return -1;
    }

    cothread_set_priority((cothread_t)thread, prio);

    return 0;
}

void pthread_cleanup_push(typeof(void (void *)) *routine, void *arg)
{
    (void)routine;
    (void)arg;
    libndsCrash(__func__);
}

void pthread_cleanup_pop(int execute)
{
    (void)execute;
    libndsCrash(__func__);
}

void pthread_testcancel(void)
{
    // Do nothing for now
}

int pthread_cancel(pthread_t thread)
{
    (void)thread;
    libndsCrash(__func__);
}

int pthread_setcancelstate(int state, int *oldstate)
{
    (void)state;
    (void)oldstate;
    libndsCrash(__func__);
}

int pthread_setcanceltype(int type, int *oldtype)
{
    (void)type;
    (void)oldtype;
    libndsCrash(__func__);
}
