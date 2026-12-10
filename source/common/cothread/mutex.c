// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <nds/cpu.h>
#include <nds/cothread.h>
#include <nds/system_counter.h>

bool ITCM_FUNC(comutex_acquire_timeout)(comutex_t *mutex, uint32_t timeout_us)
{
    bool success = false;

    if (timeout_us == 0)
    {
        // A timeout of 0 means "no timeout"
        comutex_acquire(mutex);
        success = true;
    }
    else
    {
        uint32_t old_cpsr = cpsrCriticalSectionStart();

        if (comutex_try_acquire(mutex))
        {
            success = true;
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

                if (comutex_try_acquire(mutex))
                {
                    systemCounterTaskRemove(&task);
                    success = true;
                    break;
                }

                // If we couldn't acquire the mutex, and the task is no longer
                // active, we have timed out.
                if (!systemCounterTaskIsActive(&task))
                    break;
            }
        }

        cpsrCriticalSectionEnd(old_cpsr);
    }

    return success;
}
