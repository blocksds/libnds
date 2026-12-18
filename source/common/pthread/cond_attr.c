// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/exceptions.h>

#include "common/pthread/types.h"

int pthread_condattr_init(pthread_condattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_condattr_destroy(pthread_condattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_condattr_getclock(const pthread_condattr_t *restrict attr,
                              clockid_t *restrict clock_id)
{
    if ((attr == NULL) || (clock_id == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    // The system only has one timer
    *clock_id = 0;

    return 0;
}

int pthread_condattr_setclock(pthread_condattr_t *attr, clockid_t clock_id)
{
    if ((attr == NULL) || (clock_id != 0))
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_condattr_getpshared(const pthread_condattr_t *restrict attr,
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

int pthread_condattr_setpshared(pthread_condattr_t *attr, int pshared)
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
