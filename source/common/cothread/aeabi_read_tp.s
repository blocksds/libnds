// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2023-2026 Antonio Niño Díaz

#include <nds/asminc.h>
#include <nds/cpu_asm.h>

// __aeabi_read_tp() is used by GCC to get a pointer to the thread local
// storage.
//
// This is a special function that can't clobber any registers other than r0 and
// lr. This is done so that calls to this function are very fast.
//
// For the most part, this function is used from user code, which is normally
// written in Thumb.
//
// IRQ handlers don't have TLS. The function crashes with an error message if
// it's accidentally called from an IRQ handler. The reason is that allowing TLS
// usage can cause hangs. For example, if `malloc()` is used, but the `malloc()`
// mutex is taken, it will try to yield until the mutex is available, but it
// isn't possible to yield from an IRQ handler and the application will hang.

    .syntax  unified
    .arm

#ifdef ARM9
BEGIN_ASM_FUNC __aeabi_read_tp itcm
#else
BEGIN_ASM_FUNC __aeabi_read_tp
#endif

    // Check this in debug and release builds of libnds. It's very easy to use
    // TLS from an interrupt context, which can cause memory corruption issues,
    // so we should always check.

    // Threads run in system mode. Interrupts run in undefined mode.
    mrs     r0, cpsr
    and     r0, r0, #CPSR_MODE_MASK
    cmp     r0, #CPSR_MODE_SYSTEM
    bne     __aeabi_read_tp_from_irq

    ldr     r0, =__tls
    ldr     r0, [r0]
    bx      lr

    // Keep this error handler in main RAM, not ITCM
BEGIN_ASM_FUNC __aeabi_read_tp_from_irq

    // Jump to libndsCrash(), which should never return
    ldr     r0, =__aeabi_read_tp_error_msg
    ldr     r1, =libndsCrash
    bx      r1

__aeabi_read_tp_error_msg:
    .asciz "Using TLS outside of a thread"
