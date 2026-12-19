// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <time.h>
#include <unistd.h>

#include <nds/cpu.h>
#include <nds/cothread.h>
#include <nds/interrupts.h>
#include <nds/system_counter.h>

int usleep(useconds_t usec)
{
    // Configure a task to send a signal after 'usec' microseconds. Then, yield
    // and wait for it.

    uint32_t signal_id = (uint32_t)cothread_get_current() | BIT(31);

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    system_counter_task_t task;
    systemCounterTaskNewSendSignal(&task, signal_id, systemCounterUsecsToTicks(usec));

    cothread_yield_signal(signal_id);

    cpsrCriticalSectionEnd(old_cpsr);

    return 0;
}

int nanosleep(const struct timespec *duration, struct timespec *rem)
{
    // Signals aren't supported at the moment so we can't be interrupted (and we
    // never need to write the remaining time to wait).
    (void)rem;

    if (duration == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    // The resolution of the system timer is in the order of microseconds.
    // Convert everything to microseconds, and have a minimum delay of 2
    // microseconds.
    uint64_t timeout_us = (duration->tv_sec * 1000000) + (duration->tv_nsec / 1000);
    if (timeout_us < 2)
        timeout_us = 2;

    // TODO: In theory we could use swiDelay() or have other ways to do small
    // waits, but nanosleep() only specifies a minimum delay, not maximum, so
    // let's not worry about it unless it becomes a problem.
    usleep(timeout_us);

    return 0;
}

unsigned int sleep(unsigned int seconds)
{
    usleep(seconds * 1000000);
    return 0;
}
