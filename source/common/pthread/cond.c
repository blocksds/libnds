// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cpu.h>
#include <nds/cothread.h>
#include <nds/system_counter.h>

#include "common/pthread/types.h"

int pthread_cond_init(pthread_cond_t *cond, pthread_condattr_t *cond_attr)
{
    (void)cond_attr;

    if (cond == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_cond_t *internal = (libnds_pthread_cond_t *)cond;

    internal->waiting_threads = 0;

    return 0;
}

int pthread_cond_destroy(pthread_cond_t *cond)
{
    if (cond == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    int ret;

    libnds_pthread_cond_t *internal = (libnds_pthread_cond_t *)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->waiting_threads > 0)
    {
        errno = EBUSY;
        ret = -1;
    }
    else
    {
        ret = 0;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int pthread_cond_signal(pthread_cond_t *cond)
{
    if (cond == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    libnds_pthread_cond_t *internal = (libnds_pthread_cond_t *)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (cothread_send_signal_count(signal_id, 1))
    {
        internal->waiting_threads--;

        cothread_yield();
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_cond_broadcast(pthread_cond_t *cond)
{
    if (cond == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_cond_t *internal = (libnds_pthread_cond_t *)cond;

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (cothread_send_signal(signal_id))
    {
        internal->waiting_threads = 0;

        cothread_yield();
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_cond_wait(pthread_cond_t *cond, pthread_mutex_t *mutex)
{
    if ((cond == NULL) || (mutex == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    libnds_pthread_cond_t *internal = (libnds_pthread_cond_t *)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();
    {
        pthread_mutex_unlock(mutex);

        internal->waiting_threads++;

        cothread_yield_signal(signal_id);

        pthread_mutex_lock(mutex);
    }
    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_cond_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                           const struct timespec *abstime)
{
    if ((cond == NULL) || (mutex == NULL) || (abstime == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    uint64_t timeout_us = (abstime->tv_sec * 1000000) + (abstime->tv_nsec / 1000);

    int ret;

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    libnds_pthread_cond_t *internal = (libnds_pthread_cond_t *)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();
    {
        pthread_mutex_unlock(mutex);

        internal->waiting_threads++;

        // Use the same signal ID that we use to wake up threads waiting for
        // this conditional variable
        system_counter_task_t task;
        systemCounterTaskNewSendSignal(&task, signal_id,
                                       systemCounterUsecsToTicks(timeout_us));

        cothread_yield_signal(signal_id);

        if (systemCounterTaskIsActive(&task))
        {
            // If the task is still active, the thread can only wake up if it
            // has successfully received a signal.
            systemCounterTaskRemove(&task);
            ret = 0;
        }
        else
        {
            // If we couldn't acquire the mutex, and the task is no longer
            // active, we have timed out.
            errno = ETIMEDOUT;
            ret = -1;
        }

        pthread_mutex_lock(mutex);
    }
    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}
