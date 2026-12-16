// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cpu.h>
#include <nds/cothread.h>

#include "common/pthread/types.h"

int pthread_barrier_init(pthread_barrier_t *restrict barrier,
                         const pthread_barrierattr_t *restrict attr, unsigned count)
{
    (void)attr;

    if ((barrier == NULL) || (count == 0))
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_barrier_t *internal = (libnds_pthread_barrier_t *)barrier;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    internal->expected = count;
    internal->waiting = 0;

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int pthread_barrier_destroy(pthread_barrier_t *barrier)
{
    if (barrier == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    int ret;

    libnds_pthread_barrier_t *internal = (libnds_pthread_barrier_t *)barrier;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->waiting == 0)
    {
        internal->expected = 0;
        internal->waiting = 0;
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

int pthread_barrier_wait(pthread_barrier_t *barrier)
{
    if (barrier == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    int ret;

    libnds_pthread_barrier_t *internal = (libnds_pthread_barrier_t *)barrier;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->expected == 0)
    {
        errno = EINVAL;
        ret = -1;
    }
    else
    {
        const uint32_t signal_id = BIT(31) | (uintptr_t)internal;

        if (internal->waiting == 0)
            ret = PTHREAD_BARRIER_SERIAL_THREAD;
        else
            ret = 0;

        internal->waiting++;
        if (internal->waiting == internal->expected)
        {
            internal->waiting = 0; // Reset barrier
            cothread_send_signal(signal_id);
        }
        else
        {
            cothread_yield_signal(signal_id);
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}
