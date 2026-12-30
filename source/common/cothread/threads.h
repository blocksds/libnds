// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#ifndef LIBNDS_THREADS_H__
#define LIBNDS_THREADS_H__

#include <nds/cothread.h>

void cothread_list_active_add_ctx(cothread_info_t *ctx);

cothread_t cothread_create_internal(cothread_info_t *ctx,
                                    int (*entrypoint)(void *), void *arg,
                                    void *stack_base, void *stack_top,
                                    void *tls, int8_t priority, uint16_t flags);

__attribute__((noreturn))
int cothread_start(int argc, char **argv);

#endif // LIBNDS_THREADS_H__
