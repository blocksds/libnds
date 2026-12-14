// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cpu.h>
#include <nds/cothread.h>

int pthread_barrier_init(pthread_barrier_t *restrict barrier,
                         const pthread_barrierattr_t *restrict attr, unsigned count)
{
    (void)attr;

    if ((barrier == NULL) || (count == 0))
    {
        errno = EINVAL;
        return -1;
    }

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    barrier->expected = count;
    barrier->waiting = 0;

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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (barrier->waiting == 0)
    {
        barrier->expected = 0;
        barrier->waiting = 0;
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

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (barrier->expected == 0)
    {
        errno = EINVAL;
        ret = -1;
    }
    else
    {
        const uint32_t signal_id = BIT(31) | (uintptr_t)barrier;

        if (barrier->waiting == 0)
            ret = PTHREAD_BARRIER_SERIAL_THREAD;
        else
            ret = 0;

        barrier->waiting++;
        if (barrier->waiting == barrier->expected)
        {
            barrier->waiting = 0; // Reset barrier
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
