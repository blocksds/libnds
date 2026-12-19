// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#ifndef LIBNDS_PTHREAD_TYPES_H__
#define LIBNDS_PTHREAD_TYPES_H__

#include <assert.h>
#include <pthread.h>
#include <stdint.h>

#include <nds/cothread.h>

typedef struct
{
    size_t stack_size;  // Thread stack size
    bool detached;      // true if the thread is detached
    int8_t priority;    // Initial priority
}
libnds_pthread_attr_t;
static_assert(sizeof(pthread_attr_t) >= sizeof(libnds_pthread_attr_t));

static_assert(sizeof(cothread_t) == sizeof(pthread_t));

typedef struct
{
    cothread_t owner;
    comutex_t mutex;
}
libnds_pthread_spinlock_t;
static_assert(sizeof(pthread_spinlock_t) >= sizeof(libnds_pthread_spinlock_t));

typedef struct
{
    uint8_t type;
}
libnds_pthread_mutexattr_t;
static_assert(sizeof(pthread_mutexattr_t) >= sizeof(libnds_pthread_mutexattr_t));

typedef struct
{
    cothread_t owner;
    comutex_t lock;
    uint8_t type;
    uint16_t recursion;
}
libnds_pthread_mutex_t;
static_assert(sizeof(pthread_mutex_t) >= sizeof(libnds_pthread_mutex_t));

typedef struct
{
    uint8_t expected;
    uint8_t waiting;
}
libnds_pthread_barrier_t;
static_assert(sizeof(pthread_barrier_t) >= sizeof(libnds_pthread_barrier_t));

typedef struct
{
    uint8_t done;
}
libnds_pthread_once_t;
static_assert(sizeof(pthread_once_t) >= sizeof(libnds_pthread_once_t));

typedef struct
{
    uint8_t unused;
}
libnds_pthread_condattr_t;
static_assert(sizeof(pthread_condattr_t) >= sizeof(libnds_pthread_condattr_t));

typedef struct
{
    uint16_t waiting_threads;
}
libnds_pthread_cond_t;
static_assert(sizeof(pthread_cond_t) >= sizeof(libnds_pthread_cond_t));

typedef struct
{
    cothread_t thread_writing;
    uint16_t threads_reading_count;
}
libnds_pthread_rwlock_t;
static_assert(sizeof(pthread_rwlock_t) >= sizeof(libnds_pthread_rwlock_t));

// -----------------------------------------------------------------------------

typedef struct
{
    cothread_t thread_id;
    void *data;
}
libnds_pthread_key_entry_t;

typedef struct
{
    void (*destructor)(void*);
    libnds_pthread_key_entry_t *entries;
    uint16_t allocated_entries;
    uint16_t used_entries;
    comutex_t lock;
}
libnds_pthread_key_internal_t;

typedef struct
{
    libnds_pthread_key_internal_t *info;
}
libnds_pthread_key_t;
static_assert(sizeof(pthread_key_t) >= sizeof(libnds_pthread_key_t));

#endif // LIBNDS_PTHREAD_TYPES_H__
