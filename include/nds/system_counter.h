// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

/// @file nds/system_counter.h
///
/// @brief Contains a system tick counter that can be used by other parts of
/// libnds and other libraries and user code.
///
/// The system counter requires timer LIBNDS_TIMER_SYSTEM_COUNTER and system
/// counter tasks also require timer LIBNDS_TIMER_TICK_DISPATCHER.

#ifndef LIBNDS_NDS_SYSTEM_COUNTER_H__
#define LIBNDS_NDS_SYSTEM_COUNTER_H__

#ifdef __cplusplus
extern "C" {
#endif

// The bus frequency is 33.513982 MHz (a resolution of around 30 ns). A timer
// with a divider of 1 would trigger interrupts 8 times per frame, which is
// quite costly.
//
// The system tick counter uses a divider of 64, so the timer frequency is
// 523.656 KHz (a resolution of around 2 us). This way there is only an
// interrupt every 8 frames.

#include <nds/cothread.h>
#include <nds/ndstypes.h>
#include <nds/timers.h>

/// This gets the current value of the system tick counter.
///
/// @return
///     A 64-bit value with the number of ticks.
uint64_t systemCounterGetTicks(void);

/// Initializes the system tick counter using a timer.
///
/// It uses the timer with index LIBNDS_TIMER_TICK_COUNTER.
void systemCounterSetup(void);

/// Converts system counter ticks to microseconds.
///
/// @param ticks
///     Number of ticks.
/// @return
///     Number of microseconds.
static inline u32 systemCounterTicksToUsec(u32 ticks)
{
    return (((u64)ticks) * 1000000) / (BUS_CLOCK / 64);
}

/// Converts system counter ticks to milliseconds.
///
/// @param ticks
///     Number of ticks.
/// @return
///     Number of milliseconds.
static inline u32 systemCounterTicksToMsec(u32 ticks)
{
    return (((u64)ticks) * 1000) / (BUS_CLOCK / 64);
}

/// Converts microseconds to system counter ticks.
///
/// @param us
///     Number of microseconds (max 4100943701 us).
/// @return
///     Number of ticks.
static inline u32 systemCounterUsecsToTicks(u32 us)
{
    return ((u64)us * (BUS_CLOCK / 64)) / 1000000;
}

/// Converts milliseconds to system counter ticks.
///
/// @param ms
///     Number of milliseconds (max 4100943 ms).
/// @return
///     Number of ticks.
static inline u32 systemCounterMsecsToTicks(u32 ms)
{
    return ((u64)ms * (BUS_CLOCK / 64)) / 1000;
}

// -----------------------------------------------------------------------------

/// Callback that gets called when a system counter task is triggered.
///
/// @param arg
///     Argument passed to `systemCounterTaskNew()` when the task was created.
///
/// @return
///     The ticks to the next trigger of this task (you can use helpers
///     systemCounterUsecsToTicks() or systemCounterMsecsToTicks() to calculate
///     the right value). If the value returned is 0, the task stops.
typedef uint32_t (*systemCounterTaskHandler)(void *arg);

typedef struct
{
    systemCounterTaskHandler handler; // User handler
    void *handler_arg;      // Value passed to the handler
    uint64_t target_ticks;  // system counter ticks when the event will happen
    void *next;             // Pointer to the next system_counter_task_t
}
system_counter_task_t;

/// Schedules a system counter task.
///
/// This uses the system counter to schedule a task after a specified time.
/// Use helpers systemCounterUsecsToTicks() and systemCounterMsecsToTicks() to
/// calculate the ticks easier.
///
/// Optionally, you can define a handler that gets called when the specified
/// time has passed. The handler receives the value in `handler_arg`.
///
/// @param task
///     Pointer to the task context to setup.
/// @param handler
///     Callback to be called after the specified number of ticks. It must not
///     be NULL.
/// @param handler_arg
///     Argument to pass to the handler.
/// @param next_event_ticks
///     Number of ticks to wait for the first occurrence of the task.
void systemCounterTaskNew(system_counter_task_t *task,
                          systemCounterTaskHandler handler, void *handler_arg,
                          uint32_t next_event_ticks);

/// Deschedules a task.
///
/// @param task
///     The task to be removed.
///
/// @return
///     It returns true on success, false on failure (if the task wasn't already
///     scheduled).
bool systemCounterTaskRemove(system_counter_task_t *task);

/// Checks if a task is active or not.
///
/// @param task
///     The task to be checked.
///
/// @return
///     It returns true if the task is still scheduled, false otherwise.
bool systemCounterTaskIsActive(system_counter_task_t *task);

/// Shedules a task that signals a semaphore after the specified delay.
///
/// Use helpers systemCounterUsecsToTicks() and systemCounterMsecsToTicks() to
/// calculate the ticks easier.
///
/// @param task
///     Pointer to the task context to setup.
/// @param sema
///     Sempahore to signal.
/// @param next_event_ticks
///     Number of ticks to wait.
void systemCounterTaskNewSignalSemaphore(system_counter_task_t *task, cosema_t *sema,
                                         uint32_t next_event_ticks);

/// Shedules a task that sends a signal to all threads after the specified delay.
///
/// Use helpers systemCounterUsecsToTicks() and systemCounterMsecsToTicks() to
/// calculate the ticks easier.
///
/// @param task
///     Pointer to the task context to setup.
/// @param signal_id
///     Signal ID to send.
/// @param next_event_ticks
///     Number of ticks to wait.
void systemCounterTaskNewSendSignal(system_counter_task_t *task, uint32_t signal_id,
                                    uint32_t next_event_ticks);

#ifdef __cplusplus
}
#endif

#endif // LIBNDS_NDS_SYSTEM_COUNTER_H__
