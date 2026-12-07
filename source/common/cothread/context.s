// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#include <nds/asminc.h>
#include <nds/cpu_asm.h>
#include <nds/cothread_asm.h>

    .syntax unified
    .arm


// This function is meant to be called from "yield" functions.
//
// The PC saved in the thread context is the LR when calling this function, so
// the thread resumes from the point right after calling it.
//
// We don't need to save r0-r3 from this function. The thread is yielding
// manually, which means it has used a function call, and the compiler only
// expects registers {r4-r11, lr} to be preserved.
//
// This means this function isn't useful to preempt threads from an IRQ handler
// because some parts of the CPU context aren't saved.
#ifdef ARM9
BEGIN_ASM_FUNC cothread_context_save_and_load_next_active_thread itcm
#else
BEGIN_ASM_FUNC cothread_context_save_and_load_next_active_thread
#endif

    // Save active context

    ldr     r0, =cothread_active
    ldr     r0, [r0] // The CPU state is right at the start of the context

    add     r0, #COTHREAD_INFO_CPU_R4_OFFSET // Skip r0-r3
    stmia   r0!, {r4-r12, sp, lr} // r12 isn't needed, but it's faster to save it

    // When saving CPSR we need to check LR to see if the return function was in
    // ARM or Thumb mode so that we can set the Thumb flag in CPSR as well.
    // This is needed because the function that has called us may be in Thumb,
    // and CPSR is modified when jumping here, running in ARM mode.
    mrs     r1, cpsr
    tst     lr, #1
    orrne   r1, #CPSR_FLAG_THUMB
    str     r1, [r0, #4] // Save cpsr

    str     lr, [r0] // Save pc

    // Falltrough

// This gets the first context in the list of active threads, sets it as active
// thread, and jumps to it. It doesn't save the previous context. This is useful
// when a thread has finished and it has to jump to the next one, or when the
// multithreading system needs to start.
BEGIN_ASM_FUNC_NO_SECTION cothread_context_load_next_active_thread

    // Get the first thread in the list of active threads and set it as the
    // current thread.
    bl      cothread_list_active_get_and_remove_first_ctx // ARM code
    bl      cothread_set_active_thread

    // Falltrough

// This function switches to abort mode to do the context change because it
// isn't possible to set CPSR, PC and update the Thumb/ARM execution mode with a
// single instruction. Modifying CPSR by hand has undefined results when
// changing the Thumb flag, for example. The only safe way to do it is to switch
// to a privileged mode with its own spsr (like abort) and switch from there.
// The abort handler of the BIOS sets the stack pointer as soon as it starts, so
// this doesn't break the abort handler either.
BEGIN_ASM_FUNC_NO_SECTION cothread_context_load_active_thread

    // Load active thread context

    ldr     r0, =cothread_active
    ldr     r0, [r0] // The CPU state is right at the start of the context

    ldr     sp, [r0, #COTHREAD_INFO_CPU_SP_OFFSET]
    ldr     lr, [r0, #COTHREAD_INFO_CPU_LR_OFFSET]

    msr     cpsr, #(CPSR_MODE_ABORT | CPSR_FLAG_IRQ_DIS) // Keep IRQs off

    ldr     r1, [r0, #COTHREAD_INFO_CPU_CPSR_OFFSET]
    // Force interrupts to be enabled whenever a thread is resumed. When
    // yielding, we have to set CPSR.I so that there are no race conditions,
    // but we want it to be clear when we resume the thread or all interrupts
    // will be disabled.
    bic     r1, r1, #CPSR_FLAG_IRQ_DIS
    msr     spsr, r1

    ldr     lr, [r0, #COTHREAD_INFO_CPU_PC_OFFSET]

    ldmia   r0, {r0-r12}

    movs    r15, r14 // Return from abort mode

    .end
