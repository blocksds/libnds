// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2024 Adrian "asie" Siekierka
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <threads.h>
#include <time.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>

#include "common/threads/types.h"

int thrd_create(thrd_t *thr, thrd_start_t func, void *arg)
{
    cothread_t thread = cothread_create((cothread_entrypoint_t)(uintptr_t)func, arg, 0, 0);

    if (thread < 0)
    {
        return errno == ENOMEM ? thrd_nomem : thrd_error;
    }
    else
    {
        if (thr != NULL)
            *thr = (thrd_t)thread;

        return thrd_success;
    }
}

int thrd_join(thrd_t thr, int *res)
{
    if (thr == 0)
        return thrd_error;

    if (cothread_is_detached((cothread_t)thr))
        return thrd_error;

    while (!cothread_has_joined((cothread_t)thr))
        cothread_yield();

    if (res != NULL)
        *res = cothread_get_exit_code((cothread_t)thr);

    if (cothread_delete((cothread_t)thr) != 0)
        libndsCrash(__func__);

    return thrd_success;
}

thrd_t thrd_current(void)
{
    return (thrd_t)cothread_get_current();
}

int thrd_detach(thrd_t thr)
{
    if (thr == 0)
        return thrd_error;

    if (cothread_detach((cothread_t)thr) == 0)
        return thrd_success;
    else
        return thrd_error;
}

int thrd_equal(thrd_t thr0, thrd_t thr1)
{
    return thr0 == thr1;
}

void thrd_yield(void)
{
    cothread_yield();
}

int thrd_sleep(const struct timespec *duration, struct timespec *remaining)
{
    if (duration == NULL)
        return thrd_error;

    // Signals aren't supported at the moment so we can't be interrupted (and we
    // never need to write the remaining time to wait).
    nanosleep(duration, remaining);

    return 0;
}

__attribute__((noreturn))
void thrd_exit(int res)
{
    cothread_exit(res);
}
