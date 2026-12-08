// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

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

unsigned int sleep(unsigned int seconds)
{
    usleep(seconds * 1000000);
    return 0;
}
