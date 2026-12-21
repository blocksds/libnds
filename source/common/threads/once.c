// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <threads.h>

#include <nds/cpu.h>

#include "common/threads/types.h"

void call_once(once_flag *flag, void (*init_routine)(void))
{
    if ((flag == NULL) || (init_routine == NULL))
        return;

    bool call_routine = false;

    libnds_once_flag *internal = (libnds_once_flag *)flag;

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    if (internal->done == 0)
    {
        call_routine = true;
        internal->done = 1;
    }

    cpsrCriticalSectionEnd(old_cpsr);

    if (call_routine)
        init_routine();
}
