// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include "common/pthread/types.h"

int pthread_barrierattr_destroy(pthread_barrierattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_barrierattr_init(pthread_barrierattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_barrierattr_getpshared(const pthread_barrierattr_t *restrict attr,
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

int pthread_barrierattr_setpshared(pthread_barrierattr_t *attr, int pshared)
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
