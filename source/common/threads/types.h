// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#ifndef LIBNDS_THREADS_TYPES_H__
#define LIBNDS_THREADS_TYPES_H__

#include <assert.h>
#include <threads.h>

#include <nds/cothread.h>

static_assert(sizeof(cothread_t) == sizeof(thrd_t));

typedef struct
{
    cothread_t owner;
    comutex_t lock;
    uint8_t type;
    uint16_t recursion;
}
libnds_mtx_t;
static_assert(sizeof(mtx_t) >= sizeof(libnds_mtx_t));

#endif // LIBNDS_THREADS_TYPES_H__
