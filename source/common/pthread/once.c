// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>

#include <nds/cpu.h>

#include "common/pthread/types.h"

int pthread_once(pthread_once_t *once_control, void (*init_routine)(void))
{
    if ((once_control == NULL) || (init_routine == NULL))
    {
        errno = EINVAL;
        return -1;
    }

    bool call_routine = false;

    libnds_pthread_once_t *internal = (libnds_pthread_once_t *)once_control;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->done == 0)
    {
        call_routine = true;
        internal->done = 1;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    if (call_routine)
        init_routine();

    return 0;
}
