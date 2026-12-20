// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>
#include <nds/system_counter.h>

#include "common/pthread/types.h"

int pthread_mutex_init(pthread_mutex_t *restrict mutex,
                       const pthread_mutexattr_t *restrict attr)
{
    uint8_t type = PTHREAD_MUTEX_DEFAULT;

    if (attr)
    {
        libnds_pthread_mutexattr_t *internal_attr = (libnds_pthread_mutexattr_t *)attr;

        type = internal_attr->type;
    }

    libnds_pthread_mutex_t *internal = (libnds_pthread_mutex_t *)mutex;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comutex_init(&(internal->lock));
    internal->owner = 0;
    internal->recursion = 0;
    internal->type = type;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_mutex_destroy(pthread_mutex_t *mutex)
{
    if (mutex == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_mutex_t *internal = (libnds_pthread_mutex_t *)mutex;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    int ret = 0;

    if (internal->owner == 0)
    {
        internal->type = 0;
    }
    else
    {
        errno = EBUSY;
        ret = -1;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_mutex_consistent(pthread_mutex_t *mutex)
{
    (void)mutex;

    // Robust mutexes aren't implemented
    errno = EINVAL;
    return -1;
}

int pthread_mutex_getprioceiling(const pthread_mutex_t *restrict mutex,
                                 int *restrict prioceiling)
{
    if ((mutex == NULL) || (prioceiling == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    *prioceiling = 0;
    return 0;
}

int pthread_mutex_setprioceiling(pthread_mutex_t *restrict mutex,
                                 int prioceiling, int *restrict old_ceiling)
{
    if ((mutex == NULL) || (old_ceiling == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    if (prioceiling != 0)
    {
        errno = EINVAL;
        return -1;
    }

    *old_ceiling = 0;
    return 0;
}

int pthread_mutex_trylock(pthread_mutex_t *mutex)
{
    if (mutex == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    int ret = -1;

    libnds_pthread_mutex_t *internal = (libnds_pthread_mutex_t *)mutex;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (internal->type == PTHREAD_MUTEX_NORMAL)
    {
        if (comutex_try_acquire(&(internal->lock)))
        {
            internal->owner = current_thread;
            ret = 0;
        }
        else
        {
            errno = EBUSY;
        }
    }
    else if (internal->type == PTHREAD_MUTEX_ERRORCHECK)
    {
        if (comutex_try_acquire(&(internal->lock)))
        {
            internal->owner = current_thread;
            ret = 0;
        }
        else
        {
            if (internal->owner == current_thread)
                errno = EDEADLK;
            else
                errno = EBUSY;
        }
    }
    else if (internal->type == PTHREAD_MUTEX_RECURSIVE)
    {
        if (internal->owner == current_thread)
        {
            // Check limit
            static_assert(sizeof(internal->recursion) == 2);

            if (internal->recursion == UINT16_MAX)
            {
                errno = EAGAIN;
            }
            else
            {
                internal->recursion++;
                ret = 0;
            }
        }
        else if (internal->owner == 0)
        {
            assert(internal->recursion == 0);

            if (comutex_try_acquire(&(internal->lock)))
            {
                internal->owner = current_thread;
                internal->recursion = 1;
                ret = 0;
            }
            else
            {
                errno = EBUSY;
            }
        }
        else
        {
            errno = EBUSY;
        }
    }
    else
    {
        errno = ENOTRECOVERABLE;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_mutex_lock(pthread_mutex_t *mutex)
{
    libnds_pthread_mutex_t *internal = (libnds_pthread_mutex_t *)mutex;

    const uint32_t signal_id = BIT(31) | (uintptr_t)&(internal->lock);

    while (1)
    {
        int ret = pthread_mutex_trylock(mutex);
        if (ret == 0)
            break;

        // If the lock is busy, wait. If we get any other error, exit
        if (errno != EBUSY)
            return -1;

        cothread_yield_signal(signal_id);
    }

    return 0;
}

int pthread_mutex_timedlock(pthread_mutex_t *restrict mutex,
                            const struct timespec *restrict abstime)
{
    if ((mutex == NULL) || (abstime == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    uint64_t timeout_us = (abstime->tv_sec * 1000000) + (abstime->tv_nsec / 1000);

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (pthread_mutex_trylock(mutex) == 0)
    {
        ret = 0;
    }
    else
    {
        libnds_pthread_mutex_t *internal = (libnds_pthread_mutex_t *)mutex;

        // Use the same signal ID that comutex_release() uses so that this
        // thread wakes up if either the timeout finishes or the mutex has
        // received a signal.
        uint32_t signal_id = BIT(31) | (uintptr_t)&(internal->lock);

        system_counter_task_t task;
        systemCounterTaskNewSendSignal(&task, signal_id,
                                        systemCounterUsecsToTicks(timeout_us));

        while (1)
        {
            // Wait for either a timeout or a release signal from the mutex
            cothread_yield_signal(signal_id);

            if (pthread_mutex_trylock(mutex) == 0)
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

            // If we couldn't acquire the mutex, and the task is no longer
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

int pthread_mutex_unlock(pthread_mutex_t *mutex)
{
    if (mutex == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    int ret = -1;

    libnds_pthread_mutex_t *internal = (libnds_pthread_mutex_t *)mutex;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (internal->type == PTHREAD_MUTEX_NORMAL)
    {
        comutex_release(&(internal->lock));
        internal->owner = 0;
        ret = 0;
    }
    else if (internal->type == PTHREAD_MUTEX_ERRORCHECK)
    {
        if (internal->owner == current_thread)
        {
            comutex_release(&(internal->lock));
            internal->owner = 0;
            ret = 0;
        }
        else
        {
            errno = EPERM;
        }
    }
    else if (internal->type == PTHREAD_MUTEX_RECURSIVE)
    {
        if (internal->owner == current_thread)
        {
            internal->recursion--;
            if (internal->recursion == 0)
            {
                comutex_release(&(internal->lock));
                internal->owner = 0;
            }
            ret = 0;
        }
        else if (internal->owner == 0)
        {
            errno = EPERM; // TODO: What should we return?
        }
        else
        {
            errno = EPERM;
        }
    }
    else
    {
        errno = ENOTRECOVERABLE;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}
