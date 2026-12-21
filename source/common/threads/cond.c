// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <threads.h>

#include <nds/cothread.h>
#include <nds/cpu.h>
#include <nds/system_counter.h>

#include "common/threads/types.h"

int cnd_init(cnd_t *cond)
{
    if (cond == NULL)
        return thrd_error;

    libnds_cnd_t *internal = (libnds_cnd_t *)cond;

    internal->waiting_threads = 0;

    return thrd_success;
}

void cnd_destroy(cnd_t *cond)
{
    (void)cond;

    // There's nothing we can do. We could return an error code if the condition
    // variable was still being used, but the function prototype doesn't allow
    // us to even do that.
}

int cnd_signal(cnd_t *cond)
{
    if (cond == NULL)
        return thrd_error;

    libnds_cnd_t *internal = (libnds_cnd_t *)cond;

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (cothread_send_signal_count(signal_id, 1))
    {
        internal->waiting_threads--;

        cothread_yield();
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return thrd_success;
}

int cnd_broadcast(cnd_t *cond)
{
    if (cond == NULL)
        return thrd_error;

    libnds_cnd_t *internal = (libnds_cnd_t *)cond;

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (cothread_send_signal(signal_id))
    {
        internal->waiting_threads--;

        cothread_yield();
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return thrd_success;
}

int cnd_wait(cnd_t *cond, mtx_t *mtx)
{
    if ((cond == NULL) || (mtx == 0))
        return thrd_error;

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    libnds_cnd_t *internal = (libnds_cnd_t *)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();
    {
        mtx_unlock(mtx);

        internal->waiting_threads++;

        cothread_yield_signal(signal_id);

        mtx_lock(mtx);
    }
    cpsrCriticalSectionEnd(old_cpsr);

    return thrd_success;
}

int cnd_timedwait(cnd_t * restrict cond, mtx_t * restrict mtx,
                  const struct timespec * restrict ts)
{
    if ((cond == NULL) || (mtx == NULL) || (ts == NULL))
        return thrd_error;

    uint64_t timeout_us = (ts->tv_sec * 1000000) + (ts->tv_nsec / 1000);

    int ret;

    const uint32_t signal_id = BIT(31) | (uint32_t)cond;

    libnds_cnd_t *internal = (libnds_cnd_t *)cond;

    uint32_t old_cpsr = cpsrCriticalSectionStart();
    {
        mtx_unlock(mtx);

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
            ret = thrd_success;
        }
        else
        {
            // If we couldn't acquire the mutex, and the task is no longer
            // active, we have timed out.
            ret = thrd_timedout;
        }

        mtx_lock(mtx);
    }
    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}
