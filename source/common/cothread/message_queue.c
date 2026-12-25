// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <stdlib.h>

#include <nds/cpu.h>
#include <nds/cothread.h>
#include <nds/system_counter.h>

typedef struct
{
    uint16_t size; // Total number of entries
    uint16_t used; // Number of used entries
    uint16_t in_ptr, out_ptr;
    uintptr_t arr[]; // Each entry in the array is a pointer
}
comq_internal_t;

int comq_init(comq_t *mq, size_t size)
{
    if ((mq == NULL) || (size == 0))
        return COTHREAD_INVALID_VALUE;

    comq_internal_t *internal = malloc(sizeof(comq_internal_t) + sizeof(uintptr_t) * size);
    if (internal == NULL)
    {
        *mq = 0;
        return COTHREAD_NO_MEMORY;
    }

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    internal->size = size;
    internal->used = 0;
    internal->in_ptr = 0;
    internal->out_ptr = 0;

    *mq = (comq_t)internal;

    cpsrCriticalSectionEnd(old_cpsr);

    return COTHREAD_OK;
}

int comq_try_post(comq_t *mq, uintptr_t msg)
{
    if (mq == NULL)
        return COTHREAD_INVALID_VALUE;

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comq_internal_t *internal = (comq_internal_t *)(*mq);

    if (internal == NULL)
    {
        ret = COTHREAD_INVALID_VALUE;
    }
    else
    {
        if (internal->used == internal->size)
        {
            ret = COTHREAD_FULL;
        }
        else
        {
            internal->arr[internal->in_ptr] = msg;

            internal->in_ptr++;
            if (internal->in_ptr == internal->size)
                internal->in_ptr = 0;

            internal->used++;

            ret = COTHREAD_OK;
        }

        // Wake up all threads waiting for this message queue
        const uint32_t signal_id = BIT(31) | (uintptr_t)internal;
        cothread_send_signal(signal_id);
    }

    cpsrCriticalSectionEnd(old_cpsr);

     return ret;
}

int comq_post(comq_t *mq, uintptr_t msg)
{
    if (mq == NULL)
        return COTHREAD_INVALID_VALUE;

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comq_internal_t *internal = (comq_internal_t *)(*mq);

    if (internal == NULL)
    {
        ret = COTHREAD_INVALID_VALUE;
    }
    else
    {
        while (1)
        {
            // Wait in the loop while the message queue is full. Exit on other
            // return values.
            ret = comq_try_post(mq, msg);
            if (ret != COTHREAD_FULL)
                break;

            // Wait for events in this message queue
            const uint32_t signal_id = BIT(31) | (uintptr_t)internal;
            cothread_yield_signal(signal_id);
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int comq_post_timeout(comq_t *mq, uintptr_t msg, uint32_t timeout_us)
{
    int ret;

    if (timeout_us == 0)
    {
        return comq_post(mq, msg);
    }
    else
    {
        uint32_t old_cpsr = cpsrCriticalSectionStart();

        if (comq_try_post(mq, msg) == COTHREAD_OK)
        {
            ret = COTHREAD_OK;
        }
        else
        {
            comq_internal_t *internal = (comq_internal_t *)(*mq);

            // Use the same signal ID that other message queue functions use so
            // that this thread wakes up if either the timeout finishes or the
            // queue has a message.
            const uint32_t signal_id = BIT(31) | (uintptr_t)internal;

            system_counter_task_t task;
            systemCounterTaskNewSendSignal(&task, signal_id,
                                           systemCounterMsecsToTicks(timeout_us));

            while (1)
            {
                // Wait for either a timeout or a release signal from the
                // semaphore
                cothread_yield_signal(signal_id);

                // Wait in the loop while the message queue is full. Exit on
                // other return values.
                ret = comq_try_post(mq, msg);
                if (ret != COTHREAD_FULL)
                {
                    systemCounterTaskRemove(&task);
                    break;
                }

                // If we couldn't acquire the semaphore, and the task is no longer
                // active, we have timed out.
                if (!systemCounterTaskIsActive(&task))
                {
                    ret = COTHREAD_TIMEOUT;
                    break;
                }
            }
        }

        cpsrCriticalSectionEnd(old_cpsr);
    }

    return ret;
}

int comq_try_fetch(comq_t *mq, uintptr_t *msg)
{
    if (mq == NULL)
        return COTHREAD_INVALID_VALUE;

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comq_internal_t *internal = (comq_internal_t *)(*mq);

    if (internal == NULL)
    {
        ret = COTHREAD_INVALID_VALUE;
    }
    else
    {
        if (internal->used == 0)
        {
            ret = COTHREAD_EMPTY;
        }
        else
        {
            // "msg" can be NULL. In that case, drop the message
            if (msg)
                *msg = internal->arr[internal->out_ptr];

            internal->out_ptr++;
            if (internal->out_ptr == internal->size)
                internal->out_ptr = 0;

            internal->used--;

            ret = COTHREAD_OK;
        }

        // Wake up all threads waiting for this message queue
        const uint32_t signal_id = BIT(31) | (uintptr_t)internal;
        cothread_send_signal(signal_id);
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int comq_fetch(comq_t *mq, uintptr_t *msg)
{
    if (mq == NULL)
        return COTHREAD_INVALID_VALUE;

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comq_internal_t *internal = (comq_internal_t *)(*mq);

    if (internal == NULL)
    {
        ret = COTHREAD_INVALID_VALUE;
    }
    else
    {
        while (1)
        {
            // Wait in the loop while the message queue is empty. Exit on other
            // return values.
            ret = comq_try_fetch(mq, msg);
            if (ret != COTHREAD_EMPTY)
                break;

            // Wait for events in this message queue
            const uint32_t signal_id = BIT(31) | (uintptr_t)internal;
            cothread_yield_signal(signal_id);
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}

int comq_fetch_timeout(comq_t *mq, uintptr_t *msg, uint32_t timeout_us)
{
    int ret;

    if (timeout_us == 0)
    {
        return comq_fetch(mq, msg);
    }
    else
    {
        uint32_t old_cpsr = cpsrCriticalSectionStart();

        if (comq_try_fetch(mq, msg) == COTHREAD_OK)
        {
            ret = COTHREAD_OK;
        }
        else
        {
            comq_internal_t *internal = (comq_internal_t *)(*mq);

            // Use the same signal ID that other message queue functions use so
            // that this thread wakes up if either the timeout finishes or the
            // queue has a message.
            const uint32_t signal_id = BIT(31) | (uintptr_t)internal;

            system_counter_task_t task;
            systemCounterTaskNewSendSignal(&task, signal_id,
                                           systemCounterMsecsToTicks(timeout_us));

            while (1)
            {
                // Wait for either a timeout or a release signal from the
                // semaphore
                cothread_yield_signal(signal_id);

                // Wait in the loop while the message queue is empty. Exit on
                // other return values.
                ret = comq_try_fetch(mq, msg);
                if (ret != COTHREAD_EMPTY)
                {
                    systemCounterTaskRemove(&task);
                    break;
                }

                // If we couldn't acquire the semaphore, and the task is no longer
                // active, we have timed out.
                if (!systemCounterTaskIsActive(&task))
                {
                    ret = COTHREAD_TIMEOUT;
                    break;
                }
            }
        }

        cpsrCriticalSectionEnd(old_cpsr);
    }

    return ret;
}

int comq_free(comq_t *mq)
{
    if (mq == NULL)
        return COTHREAD_INVALID_VALUE;

    int ret;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    comq_internal_t *internal = (comq_internal_t *)(*mq);

    if (internal == NULL)
    {
        ret = COTHREAD_INVALID_VALUE;
    }
    else
    {
        // Make sure that there are no messages left to fetch
        if (internal->used == 0)
        {
            free(internal);
            *mq = 0; // Invalidate handle

            ret = COTHREAD_OK;
        }
        else
        {
            // Wake up all threads waiting for this message queue
            const uint32_t signal_id = BIT(31) | (uintptr_t)internal;
            cothread_send_signal(signal_id);

            ret = COTHREAD_NOT_EMPTY;
        }
    }

    cpsrCriticalSectionEnd(old_cpsr);

    return ret;
}
