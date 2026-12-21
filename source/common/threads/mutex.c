// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2024 Adrian "asie" Siekierka
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <threads.h>

#include <nds/cothread.h>
#include <nds/cpu.h>
#include <nds/system_counter.h>

#include "common/threads/types.h"

int mtx_init(mtx_t *mtx, int type)
{
    if (mtx == NULL)
        return thrd_error;

    // Check if the type is invalid
    const int valid_mask = mtx_recursive | mtx_timed;
    if ((type & ~valid_mask) != 0)
        return thrd_error;

    libnds_mtx_t *internal = (libnds_mtx_t *)mtx;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comutex_init(&(internal->lock));
    internal->owner = 0;
    internal->recursion = 0;
    internal->type = type;

    cpsrCriticalSectionEnd(old_cpsr);

    return thrd_success;
}

void mtx_destroy(mtx_t *mtx)
{
    libnds_mtx_t *internal = (libnds_mtx_t *)mtx;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    // Only disable the mutex if no thread owned it
    if (internal->owner == 0)
        internal->type = -1;

    cpsrCriticalSectionEnd(old_cpsr);
}

int mtx_trylock(mtx_t *mtx)
{
    if (mtx == NULL)
        return thrd_error;

    libnds_mtx_t *internal = (libnds_mtx_t *)mtx;

    int ret = thrd_error;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (internal->type & mtx_recursive)
    {
        if (internal->owner == current_thread)
        {
            // Check limit
            static_assert(sizeof(internal->recursion) == 2);

            if (internal->recursion == UINT16_MAX)
            {
                ret = thrd_busy;
            }
            else
            {
                internal->recursion++;
                ret = thrd_success;
            }
        }
        else if (internal->owner == 0)
        {
            assert(internal->recursion == 0);

            if (comutex_try_acquire(&(internal->lock)))
            {
                internal->owner = current_thread;
                internal->recursion = 1;
                ret = thrd_success;
            }
            else
            {
                ret = thrd_busy;
            }
        }
        else
        {
            ret = thrd_busy;
        }
    }
    else // Non-recursive mutex
    {
        if (comutex_try_acquire(&(internal->lock)))
        {
            internal->owner = current_thread;
            ret = thrd_success;
        }
        else
        {
            ret = thrd_busy;
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int mtx_lock(mtx_t *mtx)
{
    if (mtx == NULL)
        return thrd_error;

    libnds_mtx_t *internal = (libnds_mtx_t *)mtx;

    const uint32_t signal_id = BIT(31) | (uintptr_t)&(internal->lock);

    while (1)
    {
        int ret = mtx_trylock(mtx);
        if (ret == thrd_success)
            return thrd_success;

        // If the lock is busy, wait. If we get any other error, exit
        if (ret == thrd_error)
            return thrd_error;

        cothread_yield_signal(signal_id);
    }
}

int mtx_timedlock(mtx_t *restrict mtx, const struct timespec *restrict ts)
{
    if ((mtx == NULL) || (ts == NULL))
        return thrd_error;

    libnds_mtx_t *internal = (libnds_mtx_t *)mtx;

    if ((internal->type & mtx_timed) == 0)
        return thrd_error;

    uint64_t timeout_us = (ts->tv_sec * 1000000) + (ts->tv_nsec / 1000);

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (mtx_trylock(mtx) == 0)
    {
        ret = thrd_success;
    }
    else
    {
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

            int try_ret = mtx_trylock(mtx);
            if (try_ret == thrd_success)
            {
                systemCounterTaskRemove(&task);
                ret = thrd_success;
                break;
            }

            // If we get any error other than thrd_busy, exit
            if (try_ret != thrd_busy)
            {
                systemCounterTaskRemove(&task);
                ret = thrd_error;
                break;
            }

            // If we couldn't acquire the mutex, and the task is no longer
            // active, we have timed out.
            if (!systemCounterTaskIsActive(&task))
            {
                ret = thrd_timedout;
                break;
            }
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int mtx_unlock(mtx_t *mtx)
{
    if (mtx == NULL)
        return thrd_error;

    libnds_mtx_t *internal = (libnds_mtx_t *)mtx;

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    cothread_t current_thread = cothread_get_current();

    if (internal->type & mtx_recursive)
    {
        if (internal->owner == current_thread)
        {
            internal->recursion--;
            if (internal->recursion == 0)
            {
                comutex_release(&(internal->lock));
                internal->owner = 0;
            }
            ret = thrd_success;
        }
        else
        {
            ret = thrd_error;
        }
    }
    else // Non-recursive mutex
    {
        if (internal->owner == current_thread)
        {
            comutex_release(&(internal->lock));
            internal->owner = 0;
            ret = thrd_success;
        }
        else
        {
            ret = thrd_error;
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}
