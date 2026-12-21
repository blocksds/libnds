// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2024 Adrian "asie" Siekierka
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <threads.h>

#include <nds/cothread.h>

#include "common/threads/types.h"

int mtx_init(mtx_t *mtx, int type)
{
    (void)type;
    return comutex_init(mtx) ? thrd_success : thrd_error;
}

int mtx_lock(mtx_t *mtx)
{
    comutex_acquire(mtx);
    return thrd_success;
}

int mtx_trylock(mtx_t *mtx)
{
    return comutex_try_acquire(mtx) ? thrd_success : thrd_error;
}

int mtx_unlock(mtx_t *mtx)
{
    comutex_release(mtx);
    return thrd_success;
}
