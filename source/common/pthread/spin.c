// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>

#include "common/pthread/types.h"

int pthread_spin_init(pthread_spinlock_t *lock, int pshared)
{
    if (lock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    if ((pshared != PTHREAD_PROCESS_SHARED) && (pshared != PTHREAD_PROCESS_PRIVATE))
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_spinlock_t *internal = (libnds_pthread_spinlock_t *)lock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comutex_init(&(internal->mutex));
    internal->owner = 0;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_spin_destroy(pthread_spinlock_t *lock)
{
    if (lock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_spinlock_t *internal = (libnds_pthread_spinlock_t *)lock;

    if (internal->owner != 0)
    {
        errno = EBUSY;
        return -1;
    }

    return 0;
}

int pthread_spin_lock(pthread_spinlock_t *lock)
{
    if (lock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_spinlock_t *internal = (libnds_pthread_spinlock_t *)lock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (internal->owner == current_thread)
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EDEADLK;
        return -1;
    }

    comutex_acquire(&(internal->mutex));
    internal->owner = current_thread;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_spin_trylock(pthread_spinlock_t *lock)
{
    if (lock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_spinlock_t *internal = (libnds_pthread_spinlock_t *)lock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (internal->owner == current_thread)
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EDEADLK;
        return -1;
    }

    if (!comutex_try_acquire(&(internal->mutex)))
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EBUSY;
        return -1;
    }

    internal->owner = current_thread;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_spin_unlock(pthread_spinlock_t *lock)
{
    if (lock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_spinlock_t *internal = (libnds_pthread_spinlock_t *)lock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->owner != cothread_get_current())
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EPERM;
        return -1;
    }

    comutex_release(&(internal->mutex));

    internal->owner = 0;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}
