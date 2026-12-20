// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>
#include <nds/system_counter.h>

#include "common/pthread/types.h"

int pthread_rwlock_init(pthread_rwlock_t *restrict rwlock,
                        const pthread_rwlockattr_t *restrict attr)
{
    (void)attr;

    libnds_pthread_rwlock_t *internal = (libnds_pthread_rwlock_t *)rwlock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    internal->threads_reading_count = 0;
    internal->thread_writing = 0;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_rwlock_destroy(pthread_rwlock_t *rwlock)
{
    if (rwlock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_rwlock_t *internal = (libnds_pthread_rwlock_t *)rwlock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    int ret;

    if ((internal->thread_writing == 0) && (internal->threads_reading_count == 0))
    {
        ret = 0;
    }
    else
    {
        errno = EBUSY;
        ret = -1;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_rwlock_trywrlock(pthread_rwlock_t *rwlock)
{
    if (rwlock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    int ret;

    cothread_t this_thread = cothread_get_current();

    libnds_pthread_rwlock_t *internal = (libnds_pthread_rwlock_t *)rwlock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->thread_writing == this_thread)
    {
        errno = EDEADLK;
        ret = -1;
    }
    else if ((internal->thread_writing == 0) && (internal->threads_reading_count == 0))
    {
        internal->thread_writing = this_thread;
        ret = 0;
    }
    else
    {
        errno = EBUSY;
        ret = -1;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_rwlock_wrlock(pthread_rwlock_t *rwlock)
{
    const uint32_t signal_id = BIT(31) | (uintptr_t)rwlock;

    while (1)
    {
        int ret = pthread_rwlock_trywrlock(rwlock);
        if (ret == 0)
            break;

        // If the lock is busy, wait. If we get any other error, exit
        if (errno != EBUSY)
            return -1;

        cothread_yield_signal(signal_id);
    }

    return 0;
}

int pthread_rwlock_timedwrlock(pthread_rwlock_t *restrict rwlock,
                               const struct timespec *restrict abstime)
{
    if ((rwlock == NULL) || (abstime == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    uint64_t timeout_us = (abstime->tv_sec * 1000000) + (abstime->tv_nsec / 1000);

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (pthread_rwlock_trywrlock(rwlock) == 0)
    {
        ret = 0;
    }
    else
    {
        uint32_t signal_id = BIT(31) | (uintptr_t)rwlock;

        system_counter_task_t task;
        systemCounterTaskNewSendSignal(&task, signal_id,
                                       systemCounterUsecsToTicks(timeout_us));

        while (1)
        {
            // Wait for either a timeout or a release signal from the rwlock
            cothread_yield_signal(signal_id);

            if (pthread_rwlock_trywrlock(rwlock) == 0)
            {
                systemCounterTaskRemove(&task);
                ret = 0;
                break;
            }

            // If we get any error other than EBUSY, exit
            if (errno != EBUSY)
            {
                systemCounterTaskRemove(&task);
                ret = -1;
                break;
            }

            // If we couldn't acquire the rwlock, and the task is no longer
            // active, we have timed out.
            if (!systemCounterTaskIsActive(&task))
            {
                errno = ETIMEDOUT;
                ret = -1;
                break;
            }
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_rwlock_tryrdlock(pthread_rwlock_t *rwlock)
{
    if (rwlock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    int ret;

    cothread_t this_thread = cothread_get_current();

    libnds_pthread_rwlock_t *internal = (libnds_pthread_rwlock_t *)rwlock;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->thread_writing == this_thread)
    {
        errno = EDEADLK;
        ret = -1;
    }
    else if (internal->thread_writing == 0)
    {
        // Check limit
        static_assert(sizeof(internal->threads_reading_count) == 2);

        if (internal->threads_reading_count == UINT16_MAX)
        {
            errno = EAGAIN;
            ret = -1;
        }
        else
        {
            internal->threads_reading_count++;
            ret = 0;
        }
    }
    else
    {
        errno = EBUSY;
        ret = -1;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_rwlock_rdlock(pthread_rwlock_t *rwlock)
{
    const uint32_t signal_id = BIT(31) | (uintptr_t)rwlock;

    while (1)
    {
        int ret = pthread_rwlock_tryrdlock(rwlock);
        if (ret == 0)
            break;

        // If the lock is busy, wait. If we get any other error, exit
        if (errno != EBUSY)
            return -1;

        cothread_yield_signal(signal_id);
    }

    return 0;
}

int pthread_rwlock_timedrdlock(pthread_rwlock_t *restrict rwlock,
                               const struct timespec *restrict abstime)
{
    if ((rwlock == NULL) || (abstime == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    uint64_t timeout_us = (abstime->tv_sec * 1000000) + (abstime->tv_nsec / 1000);

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (pthread_rwlock_tryrdlock(rwlock) == 0)
    {
        ret = 0;
    }
    else
    {
        uint32_t signal_id = BIT(31) | (uintptr_t)rwlock;

        system_counter_task_t task;
        systemCounterTaskNewSendSignal(&task, signal_id,
                                       systemCounterUsecsToTicks(timeout_us));

        while (1)
        {
            // Wait for either a timeout or a release signal from the rwlock
            cothread_yield_signal(signal_id);

            if (pthread_rwlock_tryrdlock(rwlock) == 0)
            {
                systemCounterTaskRemove(&task);
                ret = 0;
                break;
            }

            // If we get any error other than EBUSY, exit
            if (errno != EBUSY)
            {
                systemCounterTaskRemove(&task);
                ret = -1;
                break;
            }

            // If we couldn't acquire the rwlock, and the task is no longer
            // active, we have timed out.
            if (!systemCounterTaskIsActive(&task))
            {
                errno = ETIMEDOUT;
                ret = -1;
                break;
            }
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_rwlock_unlock(pthread_rwlock_t *rwlock)
{
    if (rwlock == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    const uint32_t signal_id = BIT(31) | (uintptr_t)rwlock;

    cothread_t this_thread = cothread_get_current();

    libnds_pthread_rwlock_t *internal = (libnds_pthread_rwlock_t *)rwlock;

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->thread_writing == this_thread)
    {
        internal->thread_writing = 0;
        cothread_send_signal(signal_id);

        ret = 0;
    }
    else if (internal->threads_reading_count > 0)
    {
        internal->threads_reading_count--;
        if (internal->threads_reading_count == 0)
            cothread_send_signal(signal_id);

        ret = 0;
    }
    else
    {
        errno = EPERM;
        ret = -1;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}
