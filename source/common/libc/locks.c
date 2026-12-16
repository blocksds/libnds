// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2024-2026 Antonio Niño Díaz

#include <stdio.h>

#include <nds/cothread.h>
#include <nds/exceptions.h>
#include <nds/interrupts.h>

#include <sys/lock.h>

void *__aeabi_read_tp(void);

struct __lock
{
    bool used;
    comutex_t mutex;
    uint16_t recursion;
    void *thread_owner;
};

#define MAX_LOCKS   (FOPEN_MAX + 1)
static struct __lock locks[MAX_LOCKS];

struct __lock __lock___libc_recursive_mutex;

// -----------------------------------------------------------------------------

void __retarget_lock_init_recursive(_LOCK_T *lock)
{
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    int selection = -1;
    for (int i = 0; i < MAX_LOCKS; i++)
    {
        if (!locks[i].used)
        {
            selection = i;
            break;
        }
    }

    if (selection == -1)
        libndsCrash("R. lock init");

    *lock = &(locks[selection]);

    comutex_init(&((*lock)->mutex));
    (*lock)->recursion = 0;
    (*lock)->thread_owner = NULL;
    (*lock)->used = true;

    cpsrCriticalSectionEnd(old_cpsr);
}

void __retarget_lock_close_recursive(_LOCK_T lock)
{
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    for (int i = 0; i < MAX_LOCKS; i++)
    {
        if (&locks[i] != lock)
            continue;

        void *this_thread = __aeabi_read_tp();

        if (locks[i].thread_owner != this_thread)
            libndsCrash("R. lock close owner");

        if (locks[i].recursion != 0)
            libndsCrash("R. lock close recursion");

        locks[i].used = false;

        cpsrCriticalSectionEnd(old_cpsr);
        return;
    }

    libndsCrash("R. lock close invalid");
}

int __retarget_lock_try_acquire_recursive(_LOCK_T lock)
{
    void *this_thread = __aeabi_read_tp();
    bool acquired = false;

    comutex_acquire(&(lock->mutex));

    if (lock->thread_owner == this_thread)
    {
        lock->recursion++;
        acquired = true;
    }
    else if (lock->thread_owner == NULL)
    {
        lock->thread_owner = this_thread;
        lock->recursion++;
        acquired = true;
    }
    else
    {
        // A different thread owns this lock, we need to wait.
    }

    comutex_release(&(lock->mutex));

    return acquired;
}

void __retarget_lock_acquire_recursive(_LOCK_T lock)
{
    comutex_t *mutex = &(lock->mutex);

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    while (!__retarget_lock_try_acquire_recursive(lock))
        cothread_yield_signal(BIT(31) | (uintptr_t)mutex);

    cpsrCriticalSectionEnd(old_cpsr);
}

void __retarget_lock_release_recursive(_LOCK_T lock)
{
    void *this_thread = __aeabi_read_tp();

    comutex_acquire(&(lock->mutex));

    if (lock->thread_owner != this_thread)
        libndsCrash("R. lock release owner");

    if (lock->recursion == 0)
        libndsCrash("R. lock release recursion");

    lock->recursion--;

    if (lock->recursion == 0)
        lock->thread_owner = NULL;

    comutex_release(&(lock->mutex));
}

// -----------------------------------------------------------------------------

void __retarget_lock_init(_LOCK_T *lock)
{
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    int selection = -1;
    for (int i = 0; i < MAX_LOCKS; i++)
    {
        if (!locks[i].used)
        {
            selection = i;
            break;
        }
    }

    if (selection == -1)
        libndsCrash("Lock init");

    *lock = &(locks[selection]);

    comutex_init(&((*lock)->mutex));
    (*lock)->thread_owner = NULL;
    (*lock)->used = true;

    cpsrCriticalSectionEnd(old_cpsr);
}

void __retarget_lock_close(_LOCK_T lock)
{
    uint32_t old_cpsr = cpsrCriticalSectionStart();

    for (int i = 0; i < MAX_LOCKS; i++)
    {
        if (&locks[i] != lock)
            continue;

        void *this_thread = __aeabi_read_tp();

        if (locks[i].thread_owner != this_thread)
            libndsCrash("Lock close owner");

        locks[i].used = false;

        cpsrCriticalSectionEnd(old_cpsr);
        return;
    }

    libndsCrash("Lock close invalid");
}

int __retarget_lock_try_acquire(_LOCK_T lock)
{
    void *this_thread = __aeabi_read_tp();
    bool acquired = false;

    comutex_acquire(&(lock->mutex));

    if (lock->thread_owner == this_thread)
    {
        libndsCrash("Lock acquire twice");
    }
    else if (lock->thread_owner == NULL)
    {
        lock->thread_owner = this_thread;
        acquired = true;
    }
    else
    {
        // A different thread owns this lock, we need to wait.
    }

    comutex_release(&(lock->mutex));

    return acquired;
}

void __retarget_lock_acquire(_LOCK_T lock)
{
    comutex_t *mutex = &(lock->mutex);

    uint32_t old_cpsr = cpsrCriticalSectionStart();

    while (!__retarget_lock_try_acquire(lock))
        cothread_yield_signal(BIT(31) | (uintptr_t)mutex);

    cpsrCriticalSectionEnd(old_cpsr);
}

void __retarget_lock_release(_LOCK_T lock)
{
    void *this_thread = __aeabi_read_tp();

    comutex_acquire(&(lock->mutex));

    if (lock->thread_owner != this_thread)
        libndsCrash("Lock release owner");

    lock->thread_owner = NULL;

    comutex_release(&(lock->mutex));
}
