// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>
#include <nds/system_counter.h>

int pthread_mutex_init(pthread_mutex_t *restrict mutex,
                       const pthread_mutexattr_t *restrict attr)
{
    uint8_t type = PTHREAD_MUTEX_DEFAULT;

    if (attr)
        type = attr->type;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comutex_init(&(mutex->lock));
    mutex->owner = 0;
    mutex->recursion = 0;
    mutex->type = type;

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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    int ret = 0;

    if (mutex->owner == 0)
    {
        mutex->type = 0;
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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (mutex->type == PTHREAD_MUTEX_NORMAL)
    {
        if (comutex_try_acquire(&(mutex->lock)))
        {
            mutex->owner = current_thread;
            ret = 0;
        }
        else
        {
            errno = EBUSY;
        }
    }
    else if (mutex->type == PTHREAD_MUTEX_ERRORCHECK)
    {
        if (comutex_try_acquire(&(mutex->lock)))
        {
            mutex->owner = current_thread;
            ret = 0;
        }
        else
        {
            if (mutex->owner == current_thread)
                errno = EDEADLK;
            else
                errno = EBUSY;
        }
    }
    else if (mutex->type == PTHREAD_MUTEX_RECURSIVE)
    {
        if (mutex->owner == current_thread)
        {
            // TODO: Check limit
            mutex->recursion++;
            ret = 0;
        }
        else if (mutex->owner == 0)
        {
            assert(mutex->recursion == 0);

            if (comutex_try_acquire(&(mutex->lock)))
            {
                mutex->owner = current_thread;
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
    while (1)
    {
        int ret = pthread_mutex_trylock(mutex);
        if (ret == 0)
            break;

        // If the lock is busy, wait. If we get any other error, exit
        if (errno != EBUSY)
            return -1;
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
        // Use the same signal ID that comutex_release() uses so that this
        // thread wakes up if either the timeout finishes or the mutex has
        // received a signal.
        uint32_t signal_id = BIT(31) | (uintptr_t)mutex;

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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (mutex->type == PTHREAD_MUTEX_NORMAL)
    {
        comutex_release(&(mutex->lock));
        mutex->owner = 0;
        ret = 0;
    }
    else if (mutex->type == PTHREAD_MUTEX_ERRORCHECK)
    {
        if (mutex->owner == current_thread)
        {
            comutex_release(&(mutex->lock));
            mutex->owner = 0;
            ret = 0;
        }
        else
        {
            errno = EPERM;
        }
    }
    else if (mutex->type == PTHREAD_MUTEX_RECURSIVE)
    {
        if (mutex->owner == current_thread)
        {
            mutex->recursion--;
            if (mutex->recursion == 0)
            {
                comutex_release(&(mutex->lock));
                mutex->owner = 0;
            }
            ret = 0;
        }
        else if (mutex->owner == 0)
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
