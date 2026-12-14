// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>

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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comutex_init(&(lock->mutex));
    lock->owner = 0;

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

    if (lock->owner != 0)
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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (lock->owner == current_thread)
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EDEADLK;
        return -1;
    }

    comutex_acquire(&(lock->mutex));
    lock->owner = current_thread;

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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (lock->owner == current_thread)
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EDEADLK;
        return -1;
    }

    if (!comutex_try_acquire(&(lock->mutex)))
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EBUSY;
        return -1;
    }

    lock->owner = current_thread;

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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (lock->owner != cothread_get_current())
    {
        cpsrCriticalSectionEnd(old_cpsr);

        errno = EPERM;
        return -1;
    }

    comutex_release(&(lock->mutex));
    lock->owner = 0;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}
