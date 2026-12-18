// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <nds/cothread.h>

int sched_yield(void)
{
    cothread_yield();

    return 0;
}
