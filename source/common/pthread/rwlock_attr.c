// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include "common/pthread/types.h"

int pthread_rwlockattr_init(pthread_rwlockattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_rwlockattr_destroy(pthread_rwlockattr_t *attr)
{
    if (attr == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    return 0;
}

int pthread_rwlockattr_getpshared(const pthread_rwlockattr_t *restrict attr,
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

int pthread_rwlockattr_setpshared(pthread_rwlockattr_t *attr, int pshared)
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
