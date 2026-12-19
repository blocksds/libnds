// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/exceptions.h>

#include "common/pthread/types.h"

int pthread_attr_init(pthread_attr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_attr_t *internal = (libnds_pthread_attr_t *)attr;

    // Use a default size bigger than cothread_create()
    internal->stack_size = 4 * 1024;
    internal->detached = false;
    internal->priority = 0;

    return 0;
}

int pthread_attr_destroy(pthread_attr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    // Nothing to do

    return 0;
}

int pthread_attr_setscope(pthread_attr_t *attr, int scope)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (scope == PTHREAD_SCOPE_PROCESS)
    {
        errno = ENOTSUP;
        return -1;
    }
    else if (scope == PTHREAD_SCOPE_SYSTEM)
    {
        // This is the only one supported
        return 0;
    }
    else
    {
        errno = EINVAL;
        return -1;
    }
}

int pthread_attr_getscope(const pthread_attr_t *restrict attr,
                          int *restrict scope)
{
    if ((attr == NULL) || (scope == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    *scope = PTHREAD_SCOPE_SYSTEM;
    return 0;
}

int pthread_attr_setguardsize(pthread_attr_t *attr, size_t guardsize)
{
    if ((attr == NULL) || (guardsize != 0))
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_attr_getguardsize(const pthread_attr_t *restrict attr,
                              size_t *restrict guardsize)
{
    if ((attr == NULL) || (guardsize == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    *guardsize = 0;
    return 0;
}

int pthread_attr_setdetachstate(pthread_attr_t *attr, int detachstate)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_attr_t *internal = (libnds_pthread_attr_t *)attr;

    if (detachstate == PTHREAD_CREATE_DETACHED)
    {
        internal->detached = true;
        return 0;
    }
    else if (detachstate == PTHREAD_CREATE_JOINABLE)
    {
        internal->detached = false;
        return 0;
    }
    else
    {
        errno = EINVAL;
        return -1;
    }
}

int pthread_attr_getdetachstate(const pthread_attr_t *attr, int *detachstate)
{
    if ((attr == NULL) || (detachstate == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_attr_t *internal = (libnds_pthread_attr_t *)attr;

    *detachstate = internal->detached ? PTHREAD_CREATE_DETACHED : PTHREAD_CREATE_JOINABLE;

    return 0;
}

__attribute__((deprecated))
int pthread_attr_setstackaddr(pthread_attr_t *attr, void *stackaddr)
{
    (void)attr;
    (void)stackaddr;
    libndsCrash(__func__);
}

__attribute__((deprecated))
int pthread_attr_getstackaddr(const pthread_attr_t *restrict attr,
                              void **restrict stackaddr)
{
    (void)attr;
    (void)stackaddr;
    libndsCrash(__func__);
}

int pthread_attr_setstacksize(pthread_attr_t *attr, size_t stacksize)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (stacksize < PTHREAD_STACK_MIN)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_attr_t *internal = (libnds_pthread_attr_t *)attr;

    internal->stack_size = stacksize;

    return 0;
}

int pthread_attr_getstacksize(const pthread_attr_t *restrict attr,
                              size_t *restrict stacksize)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_attr_t *internal = (libnds_pthread_attr_t *)attr;

    *stacksize = internal->stack_size;

    return 0;
}

int pthread_attr_setstack(pthread_attr_t *attr,
                          void *stackaddr, size_t stacksize)
{
    (void)attr;
    (void)stackaddr;
    (void)stacksize;
    libndsCrash(__func__);
}

int pthread_attr_getstack(const pthread_attr_t *restrict attr,
                          void **restrict stackaddr, size_t *restrict stacksize)
{
    (void)attr;
    (void)stackaddr;
    (void)stacksize;
    libndsCrash(__func__);
}

int pthread_attr_setinheritsched(pthread_attr_t *attr, int inheritsched)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (inheritsched == PTHREAD_INHERIT_SCHED)
    {
        return 0;
    }
    else if (inheritsched == PTHREAD_EXPLICIT_SCHED)
    {
        errno = ENOTSUP;
        return -1;
    }
    else
    {
        errno = EINVAL;
        return -1;
    }
}

int pthread_attr_getinheritsched(const pthread_attr_t *restrict attr,
                                 int *restrict inheritsched)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (inheritsched)
        *inheritsched = PTHREAD_INHERIT_SCHED;

    return 0;
}

int pthread_attr_setschedparam(pthread_attr_t *restrict attr,
                               const struct sched_param *restrict param)
{
    if ((attr == NULL) || (param == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_attr_t *internal = (libnds_pthread_attr_t *)attr;

    internal->priority = param->sched_priority;

    return 0;
}

int pthread_attr_getschedparam(const pthread_attr_t *restrict attr,
                               struct sched_param *restrict param)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_attr_t *internal = (libnds_pthread_attr_t *)attr;

    if (param)
        param->sched_priority = internal->priority;

    return 0;
}

int pthread_attr_setschedpolicy(pthread_attr_t *attr, int policy)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (policy != SCHED_OTHER)
    {
        errno = ENOTSUP;
        return -1;
    }

    return 0;
}

int pthread_attr_getschedpolicy(const pthread_attr_t *restrict attr,
                                int *restrict policy)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (policy)
        *policy = SCHED_OTHER;

    return 0;
}
