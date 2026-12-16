// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/exceptions.h>

#include "common/pthread/types.h"

int pthread_mutexattr_init(pthread_mutexattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_mutexattr_t *internal = (libnds_pthread_mutexattr_t *)attr;

    internal->type = PTHREAD_MUTEX_DEFAULT;

    return 0;
}

int pthread_mutexattr_destroy(pthread_mutexattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_mutexattr_gettype(const pthread_mutexattr_t *restrict attr,
                              int *restrict type)
{
    if ((attr == NULL) || (type == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_mutexattr_t *internal = (libnds_pthread_mutexattr_t *)attr;

    *type = internal->type;

    return 0;
}

int pthread_mutexattr_settype(pthread_mutexattr_t *attr, int type)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if ((type != PTHREAD_MUTEX_ERRORCHECK) && (type != PTHREAD_MUTEX_NORMAL) &&
        (type != PTHREAD_MUTEX_RECURSIVE))
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_mutexattr_t *internal = (libnds_pthread_mutexattr_t *)attr;

    internal->type = type;

    return 0;
}

int pthread_mutexattr_getrobust(const pthread_mutexattr_t *restrict attr,
                                int *restrict robust)
{
    if ((attr == NULL) || (robust == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    *robust = PTHREAD_MUTEX_STALLED;
    return 0;
}

int pthread_mutexattr_setrobust(pthread_mutexattr_t *attr, int robust)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (robust == PTHREAD_MUTEX_ROBUST)
    {
        // Not supported, but there is no errno defined for the case in which
        // this isn't supported.
        libndsCrash(__func__);
    }
    else if (robust == PTHREAD_MUTEX_STALLED)
    {
        return 0;
    }
    else
    {
        errno = EINVAL;
        return -1;
    }
}

int pthread_mutexattr_getpshared(const pthread_mutexattr_t *restrict attr,
                                 int *restrict pshared)
{
    if ((attr == NULL) || (pshared == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    *pshared = PTHREAD_PROCESS_SHARED;
    return 0;
}

int pthread_mutexattr_setpshared(pthread_mutexattr_t *attr, int pshared)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if ((pshared != PTHREAD_PROCESS_SHARED) && (pshared != PTHREAD_PROCESS_PRIVATE))
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_mutexattr_getprotocol(const pthread_mutexattr_t *restrict attr,
                                  int *restrict protocol)
{
    if ((attr == NULL) || (protocol == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    *protocol = PTHREAD_PRIO_NONE;
    return 0;
}

int pthread_mutexattr_setprotocol(pthread_mutexattr_t *attr, int protocol)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if ((protocol == PTHREAD_PRIO_INHERIT) || (protocol == PTHREAD_PRIO_PROTECT))
    {
        libndsCrash(__func__);
    }
    else if (protocol == PTHREAD_PRIO_NONE)
    {
        return 0;
    }
    else
    {
        errno = EINVAL;
        return -1;
    }
}

int pthread_mutexattr_getprioceiling(const pthread_mutexattr_t *restrict attr,
                                     int *restrict prioceiling)
{
    if ((attr == NULL) || (prioceiling == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    *prioceiling = 0;
    return 0;
}

int pthread_mutexattr_setprioceiling(pthread_mutexattr_t *attr, int prioceiling)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if (prioceiling != 0)
    {
        libndsCrash(__func__);
    }

    return 0;
}
