// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <sched.h>

#include <nds/cothread.h>

// The scheduler of libnds can switch between something similar to SCHED_FIFO
// and SCHED_RR (when time slicing is enabled). However, threads are only
// preempted by interrupts. SCHED_FIFO and SCHED_RR expect threads to
// immediately switch to higher priority threads when they wake up, but libnds
// needs an interrupt or an explicit yield for that to happen. For this reason,
// we use SCHED_OTHER as the only supported value, with the allowed priorities
// going from 0 to 127.
//
// This is different from Linux, where SCHED_OTHER fixes the priority to 0, and
// only SCHED_FIFO/SCHED_RR can have priorities from 0 to 127.
//
// https://www.man7.org/linux/man-pages/man7/sched.7.html

int sched_yield(void)
{
    cothread_yield();

    return 0;
}

int sched_getcpu(void)
{
    // TODO: Should we return 1 in the ARM7?
    return 0;
}

int sched_get_priority_max(int policy)
{
    if (policy != SCHED_OTHER)
        return -1;

    return 127;
}

int sched_get_priority_min(int policy)
{
    if (policy != SCHED_OTHER)
        return -1;

    // cothread supports priorities down to -128, but negative values aren't
    // allowed by sched_get_priority_min().
    return 0;
}
