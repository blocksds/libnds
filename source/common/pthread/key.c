// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>

#include <nds/cothread.h>

#include "common/pthread/types.h"

int pthread_key_create(pthread_key_t *key, void (*destructor)(void*))
{
    if (key == NULL)
    {
        errno = EINVAL;
        return -1;
    }

    libnds_pthread_key_t *internal = (libnds_pthread_key_t *)key;

    internal->info = calloc(1, sizeof(libnds_pthread_key_internal_t));
    if (internal->info == NULL)
    {
        errno = ENOMEM;
        return -1;
    }

    const size_t initial_entries_count = 8;

    internal->info->entries = calloc(initial_entries_count,
                                     sizeof(libnds_pthread_key_entry_t));
    if (internal->info->entries == NULL)
    {
        free(internal->info);
        errno = ENOMEM;
        return -1;
    }

    internal->info->destructor = destructor;
    internal->info->allocated_entries = initial_entries_count;
    internal->info->used_entries = 0;
    comutex_init(&(internal->info->lock));

    return 0;
}

int pthread_key_delete(pthread_key_t key)
{
    libnds_pthread_key_t *internal = (libnds_pthread_key_t *)&key;

    // Make sure that no other thread is accessing this. We don't need to
    // release it later because we're going to free it anyway.
    comutex_acquire(&(internal->info->lock));

    // Call destructor if needed
    if (internal->info->destructor)
    {
        for (size_t i = 0; i < internal->info->used_entries; i++)
            internal->info->destructor(internal->info->entries[i].data);
    }

    free(internal->info->entries);
    free(internal->info);

    return 0;
}

void *pthread_getspecific(pthread_key_t key)
{
    libnds_pthread_key_t *internal = (libnds_pthread_key_t *)&key;

    cothread_t this_thread = cothread_get_current();

    void *ret = NULL;

    comutex_acquire(&(internal->info->lock));

    for (size_t i = 0; i < internal->info->used_entries; i++)
    {
        if (internal->info->entries[i].thread_id == this_thread)
            ret = internal->info->entries[i].data;
    }

    comutex_release(&(internal->info->lock));

    return ret;
}

int pthread_setspecific(pthread_key_t key, const void *pointer)
{
    libnds_pthread_key_t *internal = (libnds_pthread_key_t *)&key;

    cothread_t this_thread = cothread_get_current();

    comutex_acquire(&(internal->info->lock));

    // Check if this thread already has an entry in the key
    for (size_t i = 0; i < internal->info->used_entries; i++)
    {
        if (internal->info->entries[i].thread_id == this_thread)
        {
            internal->info->entries[i].data = (void *)pointer;
            goto success;
        }
    }

    // Check if there are free entries and use the first free entry
    if (internal->info->allocated_entries > internal->info->used_entries)
    {
        size_t i = internal->info->used_entries;

        internal->info->entries[i].thread_id = this_thread;
        internal->info->entries[i].data = (void *)pointer;

        internal->info->used_entries++;

        goto success;
    }

    // Double the size reserved for entries

    size_t old_entries = internal->info->allocated_entries;
    size_t new_entries = old_entries * 2;

    size_t new_size = new_entries * sizeof(libnds_pthread_key_entry_t);

    libnds_pthread_key_entry_t *new_buf = realloc(internal->info->entries, new_size);
    if (new_buf == NULL)
    {
        errno = ENOMEM;
        goto failure;
    }

    internal->info->entries = new_buf;
    internal->info->allocated_entries = new_entries;

    // Assign the new pointer

    {
        size_t i = internal->info->used_entries;

        internal->info->entries[i].thread_id = this_thread;
        internal->info->entries[i].data = (void *)pointer;

        internal->info->used_entries++;

        goto success;
    }

failure:
    comutex_release(&(internal->info->lock));

    return -1;

success:
    comutex_release(&(internal->info->lock));

    return 0;
}
