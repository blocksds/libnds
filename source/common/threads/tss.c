// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <stdlib.h>
#include <threads.h>

#include <nds/cothread.h>
#include <nds/cpu.h>
#include <nds/system_counter.h>

#include "common/threads/types.h"

int tss_create(tss_t *key, tss_dtor_t dtor)
{
    if (key == NULL)
        return thrd_error;

    libnds_tss_t *internal = (libnds_tss_t *)key;

    internal->info = calloc(1, sizeof(libnds_tss_internal_t));
    if (internal->info == NULL)
        return thrd_error;

    const size_t initial_entries_count = 8;

    internal->info->entries = calloc(initial_entries_count, sizeof(libnds_tss_entry_t));
    if (internal->info->entries == NULL)
    {
        free(internal->info);
        return thrd_error;
    }

    internal->info->destructor = dtor;
    internal->info->allocated_entries = initial_entries_count;
    internal->info->used_entries = 0;
    comutex_init(&(internal->info->lock));

    return thrd_success;
}

void tss_delete(tss_t key)
{
    if (key == 0)
        return;

    libnds_tss_t *internal = (libnds_tss_t *)&key;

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
}

void *tss_get(tss_t key)
{
    if (key == 0)
        return NULL;

    libnds_tss_t *internal = (libnds_tss_t *)&key;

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

int tss_set(tss_t key, void *pointer)
{
    if (key == 0)
        return thrd_error;

    int ret;

    libnds_tss_t *internal = (libnds_tss_t *)&key;

    cothread_t this_thread = cothread_get_current();

    comutex_acquire(&(internal->info->lock));

    // Check if this thread already has an entry in the key
    for (size_t i = 0; i < internal->info->used_entries; i++)
    {
        if (internal->info->entries[i].thread_id == this_thread)
        {
            internal->info->entries[i].data = pointer;

            internal->info->used_entries++;

            ret = thrd_success;
            goto exit;
        }
    }

    // Check if there are free entries and use the first free entry
    if (internal->info->allocated_entries > internal->info->used_entries)
    {
        size_t i = internal->info->used_entries;

        internal->info->entries[i].thread_id = this_thread;
        internal->info->entries[i].data = pointer;

        internal->info->used_entries++;

        ret = thrd_success;
        goto exit;
    }

    // Double the size reserved for entries

    size_t old_entries = internal->info->allocated_entries;
    size_t new_entries = old_entries * 2;

    size_t new_size = new_entries * sizeof(libnds_tss_entry_t);

    libnds_tss_entry_t *new_buf = realloc(internal->info->entries, new_size);
    if (new_buf == NULL)
    {
        ret = thrd_error;
        goto exit;
    }

    internal->info->entries = new_buf;
    internal->info->allocated_entries = new_entries;

    // Assign the new pointer

    {
        size_t i = internal->info->used_entries;

        internal->info->entries[i].thread_id = this_thread;
        internal->info->entries[i].data = pointer;

        internal->info->used_entries++;

        ret = thrd_success;
        goto exit;
    }

exit:
    comutex_release(&(internal->info->lock));

    return ret;
}
