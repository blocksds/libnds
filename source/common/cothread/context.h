// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2021-2023 agbabi contributors
// Copyright (C) 2026 Antonio Niño Díaz

#ifndef LIBNDS_CONTEXT_H__
#define LIBNDS_CONTEXT_H__

#include <stddef.h>
#include <stdint.h>

#include <nds/cothread.h>

// Initializes the context of a new thread.
void cothread_context_initialize(cothread_info_t *ctx, void *sp_top,
                                 int (*user_entrypoint)(void*), void *arg);

// This is called when a function thread returns
void cothread_context_thread_exit(uint32_t exit_code);

// Save CPU context, load the next thread and switch to it. To be used from
// yield functions (not from the IRQ handler).
void cothread_context_save_and_load_next_active_thread(void);

// Use this when a thread ends or when starting the multithreading system.
__attribute__((noreturn))
void cothread_context_load_next_active_thread(void);

// This function is called when a thread function ends. The value returned by
// the thread is used as argument of this function.
void cothread_context_thread_exit(uint32_t exit_code);

#endif // LIBNDS_CONTEXT_H__
