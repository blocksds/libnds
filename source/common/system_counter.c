// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <assert.h>
#include <stdlib.h>

#include <nds/cothread.h>
#include <nds/cpu_asm.h>
#include <nds/exceptions.h>
#include <nds/interrupts.h>
#include <nds/system_counter.h>
#include <nds/timers.h>

// ----------------------------------------------------------------------------

// Important: This code is expected to run from interrupt handlers, so it can't
// call malloc() or free().

system_counter_task_t *first_task = NULL;

ITCM_CODE static void systemCounterTaskInsertInPlace(system_counter_task_t *task)
{
    // Check if the list is empty
    if (first_task == NULL)
    {
        first_task = task;
        task->next = NULL;
        return;
    }

    // Check if we need to insert this before the first entry
    if (first_task->target_ticks > task->target_ticks)
    {
        task->next = first_task;
        first_task = task;
        return;
    }

    // Entries in the middle

    system_counter_task_t *iter = first_task;

    while (iter->next != NULL)
    {
        system_counter_task_t *next = iter->next;

        if (next->target_ticks > task->target_ticks)
        {
            task->next = next;
            iter->next = task;
            return;
        }

        iter = iter->next;
    }

    // We've reached the end of the list, add the task to the end
    iter->next = task;
    task->next = NULL;
}

ITCM_CODE static bool systemCounterTaskRemoveFromList(system_counter_task_t *task)
{
    if (first_task == NULL)
        return false;

    if (first_task == task)
    {
        first_task = first_task->next;
        return true;
    }

    system_counter_task_t *iter = first_task;

    while (iter->next != NULL)
    {
        if (iter->next == task)
        {
            system_counter_task_t *next = iter->next;

            iter->next = next->next;

            return true;
        }

        iter = iter->next;
    }

    return false;
}

ITCM_CODE static void systemCounterSetupTimer(uint16_t ticks)
{
    // Stop timer before setting it up
    TIMER_CR(LIBNDS_TIMER_TICK_DISPATCHER) = 0;

    TIMER_DATA(LIBNDS_TIMER_TICK_DISPATCHER) = ticks;
    TIMER_CR(LIBNDS_TIMER_TICK_DISPATCHER) = ClockDivider_64 |
                                             TIMER_IRQ_REQ | TIMER_ENABLE;
}

ITCM_CODE static void systemCounterTaskProcess(void)
{
    while (1)
    {
        if (first_task == NULL)
        {
            TIMER_CR(LIBNDS_TIMER_TICK_DISPATCHER) = 0;
            return;
        }

        system_counter_task_t *task = first_task;

        uint64_t now = systemCounterGetTicks();
        uint64_t target = task->target_ticks;

        // If we have reached the target, call the handler
        if (target <= now)
        {
            systemCounterTaskRemoveFromList(task);

            uint32_t ret = task->handler(task->handler_arg);

            // If the task has requested to be rescheduled, do it. If not, leave
            // it alone.
            if (ret > 0)
            {
                task->target_ticks += ret;
                systemCounterTaskInsertInPlace(task);
            }
        }
        else
        {
            // If not, setup timer and exit the function

            uint64_t delta = target - now;

            // If the wait time is too long, wait for as long as we can. After
            // systemCounterTaskProcess() is called, it can reschedule itself
            // again.
            //
            // The maximum delay supported by this timer in milliseconds is:
            //
            //     (UINT16_MAX * 1000) * (BUS_CLOCK / 64) = 125 ms (aprox)
            //
            // Any delay longer than that will need more than one cycle of
            // scheduling.
            if (delta > UINT16_MAX)
                delta = UINT16_MAX;

            systemCounterSetupTimer(-delta);

            return;
        }
    }
}

// This function configures the timer to fire as soon as the first task needs to
// be handled. However, it doesn't call any handler if the target time has
// already passed. Some code needs to setup other things before the timer
// interrupt is allowed to happen, like the sleep() and usleep() functions.
static void systemCounterTaskScheduleFirst(void)
{
    if (first_task == NULL)
    {
        TIMER_CR(LIBNDS_TIMER_TICK_DISPATCHER) = 0;
        return;
    }

    system_counter_task_t *task = first_task;

    uint64_t now = systemCounterGetTicks();
    uint64_t target = task->target_ticks;

    // If we have reached the target, call the handler as soon as possible.
    if (target <= now)
        target = now + 1;

    // If not, setup timer and exit the function

    uint64_t delta = target - now;

    if (delta > UINT16_MAX)
        delta = UINT16_MAX;

    systemCounterSetupTimer(-delta);
}

void systemCounterTaskNew(system_counter_task_t *task,
                          systemCounterTaskHandler handler, void *handler_arg,
                          uint32_t next_event_ticks)
{
    assert(handler);

    int oldIME = enterCriticalSection();

    uint64_t now = systemCounterGetTicks();

    task->handler = handler;
    task->handler_arg = handler_arg;
    task->target_ticks = now + next_event_ticks;

    systemCounterTaskInsertInPlace(task);

    irqSet(IRQ_TIMER(LIBNDS_TIMER_TICK_DISPATCHER), systemCounterTaskProcess);
    irqEnable(IRQ_TIMER(LIBNDS_TIMER_TICK_DISPATCHER));

    systemCounterTaskScheduleFirst();

    leaveCriticalSection(oldIME);
}

bool systemCounterTaskRemove(system_counter_task_t *task)
{
    int oldIME = enterCriticalSection();

    bool success = systemCounterTaskRemoveFromList(task);

    systemCounterTaskScheduleFirst();

    leaveCriticalSection(oldIME);

    return success;
}

bool systemCounterTaskIsActive(system_counter_task_t *task)
{
    int oldIME = enterCriticalSection();

    system_counter_task_t *iter = first_task;

    bool found = false;

    while (iter != NULL)
    {
        if (iter == task)
        {
            found = true;
            break;
        }

        iter = iter->next;
    }

    leaveCriticalSection(oldIME);

    return found;
}

static uint32_t system_counter_signal_semaphore_handler(void *arg)
{
    cosema_t *sema = arg;
    cosema_signal(sema);

    return 0;
}

void systemCounterTaskNewSignalSemaphore(system_counter_task_t *task, cosema_t *sema,
                                         uint32_t next_event_ticks)
{
    systemCounterTaskNew(task, system_counter_signal_semaphore_handler,
                         (void *)sema, next_event_ticks);
}

static uint32_t system_counter_send_signal_handler(void *arg)
{
    uint32_t signal_id = (uint32_t)arg;
    cothread_send_signal(signal_id);

    return 0;
}

void systemCounterTaskNewSendSignal(system_counter_task_t *task, uint32_t signal_id,
                                    uint32_t next_event_ticks)
{
    systemCounterTaskNew(task, system_counter_send_signal_handler,
                         (void *)signal_id, next_event_ticks);
}

// ----------------------------------------------------------------------------

// The bottom 16 bits are left as 0 so that we can create the full timer value
// by OR'ing the tick count and a timer value read from the timer register.
static volatile uint64_t libnds_tick_count;

ARM_CODE ITCM_CODE uint64_t systemCounterGetTicks(void)
{
    uint32_t old_cpsr;

    // Start critical section. Disable interrupts
    asm volatile (
        "mrs %0, cpsr\n"
        "orr r1, %0, %1\n"
        "msr cpsr, r1\n"
        : "=r" (old_cpsr) : "n" (CPSR_FLAG_IRQ_DIS) : "r1", "memory");

    uint64_t count = libnds_tick_count;

    uint16_t timer1 = TIMER_DATA(LIBNDS_TIMER_SYSTEM_COUNTER);

    COMPILER_MEMORY_BARRIER();

    uint16_t reg_if = REG_IF;

    COMPILER_MEMORY_BARRIER();

    uint16_t timer2 = TIMER_DATA(LIBNDS_TIMER_SYSTEM_COUNTER);

    // Leave critical section. Restore previous CPSR value
    asm volatile (
        "msr cpsr, %0\n"
        :: "r" (old_cpsr) : "memory");

    if ((reg_if & IRQ_TIMER(LIBNDS_TIMER_SYSTEM_COUNTER)) || (timer2 < timer1))
        count += 1 << 16;

    return count | timer2;
}

ITCM_CODE static void system_counter_handler(void)
{
    libnds_tick_count += 1 << 16;
}

void systemCounterSetup(void)
{
    timerStart(LIBNDS_TIMER_SYSTEM_COUNTER,
               ClockDivider_64, 0,
               system_counter_handler);
}
