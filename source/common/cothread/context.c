// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2021-2023 agbabi contributors
// Copyright (C) 2026 Antonio Niño Díaz

#include <nds/cpu_asm.h>
#include <nds/cothread.h>

#include "common/cothread/context.h"

void cothread_context_initialize(cothread_info_t *ctx, void *sp_top,
                                 int (*user_entrypoint)(void*), void *arg)
{
    ctx->cpu.r0 = (uintptr_t)arg;

    // Top of the thread stack
    ctx->cpu.sp = (uintptr_t)sp_top;
    // When the user entrypoint returns, jump here
    ctx->cpu.lr = (uintptr_t)cothread_context_thread_exit;
    // User function to be called
    ctx->cpu.pc = (uintptr_t)user_entrypoint;

    // Interrupts enabled by default. Decide Thumb/ARM mode based on the PC (in
    // Thumb function pointers, bit 0 is set to 1).
    ctx->cpu.cpsr = CPSR_MODE_SYSTEM | ((ctx->cpu.pc & BIT(0)) ? CPSR_FLAG_THUMB : 0);
}
