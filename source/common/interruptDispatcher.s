// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2005 Dave Murphy (WinterMute)
// Copyright (C) 2024 Adrian "asie" Siekierka
// Copyright (C) 2025-2026 Antonio Niño Díaz

#include <nds/asminc.h>
#include <nds/cothread_asm.h>
#include <nds/cpu_asm.h>

    .syntax  unified

    .arm

    .set REG_BASE,      0x04000000
    .set OFFSET_IME,    0x208
    .set OFFSET_IE,     0x210
    .set OFFSET_IF,     0x214
    .set OFFSET_AUXIE,  0x218
    .set OFFSET_AUXIF,  0x21C

// Find the highest set IRQ bit
//
// Input:
//     r0 = interrupt mask
// Output:
//     r1 = Position of the highest bit set in r0
.macro do_ctz
#ifdef ARM9
    clz     r1, r0      // This counts leading zeroes, not trailing zeroes
    rsb     r1, r1, #31 // Flip to convert to trailing zeroes: r1 = 31 - r1
#else // ARM7
    mov     r1, #0
    cmp     r0, #0x10000
    movcs   r0, r0, lsr #16
    addcs   r1, r1, #16
    tst     r0, #0xFF00
    movne   r0, r0, lsr #8
    addne   r1, r1, #8
    tst     r0, #0xF0
    movne   r0, r0, lsr #4
    addne   r1, r1, #4
    tst     r0, #0xC
    movne   r0, r0, lsr #2
    addne   r1, r1, #2
    // r0 is now equal to 0, 1, 2 or 3
    // If it's equal to 2 or 3, add 1 to r1
    add     r1, r1, r0, lsr #1
#endif
.endm

// Global interrupt dispatcher of libnds
#ifdef ARM9
BEGIN_ASM_FUNC IntrMain itcm
#else
BEGIN_ASM_FUNC IntrMain
#endif

    // Note: The BIOS saves the following registers, so we are free to use them
    // in the handler without saving them before: {r0-r3, r12, lr}

    mov     r12, #REG_BASE

    // Between writing 0 to IME and actually disabling IRQs there's a small
    // delay that can cause the dispatcher to be called with IME = 0.
    //
    // We don't know if the next thread to be loaded expects IME = 1 or IME = 0,
    // and the value of IME isn't saved in the thread context, so we can't
    // safely handle IRQs triggered with IME = 0. We expect threads to always
    // run with IME = 1 when they are resumed.
    //
    // The only safe thing for us to do is to exit if we detect the issue.
    //
    // Note: CPSR.I **can** be 1 when the IRQ dispatcher is called. The CPU can
    // jump to the IRQ vector the same cycle that we write 1 to it. However, we
    // don't need to check for it because we have the state of CPSR.I in the
    // context of each thread.
    ldr     r0, [r12, #OFFSET_IME]
    cmp     r0, #0
    moveq   pc, lr                  // if (IME == 0) return

    // We can assume that if we're here:
    // - IME = 1
    // - (IE & IF != 0) || (AUXIE & AUXIF != 0)

    ldr     r0, [r12, #OFFSET_IE]
    ldr     r2, [r12, #OFFSET_IF]
    ands    r0, r0, r2              // IE & IF

#ifdef ARM9

    moveq   pc, lr                  // if (IE & IF == 0) return

#else // ARM7

    // Check if no main IRQ bits are set. This can only happen in DSi mode, so
    // there is no need to check the __dsimode flag. If no bits are set, we need
    // to check AUX IRQs.
    beq     check_aux_irqs

#endif

    do_ctz

    mov     r0, #1
    mov     r0, r0, lsl r1

    // r0 = Mask of the IRQ with the highest priority
    // r1 = Index of IRQ with the highest priority

    str     r0, [r12, #OFFSET_IF]   // Clear that bit in IF

    // Notify the BIOS
    ldr     r2, =__irq_flags        // Symbol defined by linker script
    ldr     r3, [r2]
    orr     r3, r3, r0
    str     r3, [r2]

    // Calculate address of the IRQ vector
    ldr     r3, =irqTable
    add     r3, r3, r1, lsl #2

#ifdef ARM7
    ldr     r1, =cothread_send_irq
#endif

    // r0 = Mask of the IRQ with the highest priority
    // r1 = Address of cothread check function (ARM7)
    // r3 = Target IRQ table address

#ifdef ARM7

    b       main_irq_found

check_aux_irqs:

    ldr     r0, [r12, #OFFSET_AUXIE]
    ldr     r2, [r12, #OFFSET_AUXIF]
    ands    r0, r0, r2              // AUXIE & AUXIF

    moveq   pc, lr                  // if (AUXIE & AUXIF == 0) return

    do_ctz

    mov     r0, #1
    mov     r0, r0, lsl r1

    // r0 = Mask of the IRQ with the highest priority
    // r1 = Index of IRQ with the highest priority

    str     r0, [r12, #OFFSET_AUXIF] // Clear that bit in AUXIF

    // Notify the BIOS
    ldr     r2, =__irq_flagsaux     // Symbol defined by linker script
    ldr     r3, [r2]
    orr     r3, r3, r0
    str     r3, [r2]

    // Calculate address of the IRQ vector
    ldr     r3, =irqTableAUX
    add     r3, r3, r1, lsl #2

    ldr     r1, =cothread_send_irq_aux

    // r0 = Mask of the IRQ with the highest priority
    // r1 = Address of cothread check function (ARM7)
    // r3 = Target IRQ table address

main_irq_found:

#endif // ARM7

    // Check if there is no user IRQ handler
    ldr     r3, [r3]
    cmp     r3, #0
    beq     clear_threads_and_exit

    // If we've reached this point, we have found an interrupt handler, we have
    // cleared the IF/AUXIF bit we're going to handle, we've notified the BIOS,
    // and we've notified the cothread library.

    // Disable IME because we're going to enable interrupts in CPSR but we want
    // to let the user decide whether interrupts can be nested or not.
    str     r12, [r12, #OFFSET_IME] // Only bit 0 is used, it's okay to write
                                    // any value with bit 0 clear.

    mrs     r12, spsr // Preserve SPSR

#ifdef ARM9
    push    {r0, r12, lr} // {IRQ bit, spsr_irq, lr_irq}
#else
    push    {r0-r1, r12, lr}  // {IRQ bit, cothread function, spsr_irq, lr_irq}
#endif

    // Enable IRQ and FIQ, set mode to Undefined to use its stack
    msr     cpsr, #CPSR_MODE_UNDEFINED

    // Call user handler
    push    {lr} // {lr_und}
#ifdef ARM9
    blx     r3
#else
    adr     lr, interrupt_return
    bx      r3
interrupt_return:
#endif
    pop     {lr} // {lr_und}

    // Disable IRQs while in undefined mode. IRQs can still be triggered the
    // cycle that we disable them, and it isn't safe to be interrupted while in
    // IRQ mode.
    msr     cpsr, #(CPSR_MODE_UNDEFINED | CPSR_FLAG_IRQ_DIS | CPSR_FLAG_FIQ_DIS)

    // Return to IRQ mode with IRQs and FIQs disabled
    msr     cpsr, #(CPSR_MODE_IRQ | CPSR_FLAG_IRQ_DIS | CPSR_FLAG_FIQ_DIS)

#ifdef ARM9
    pop     {r0, r12, lr} // {IRQ bit, spsr_irq, lr_irq}
#else
    pop     {r0-r1, r12, lr} // {IRQ bit, cothread function, spsr_irq, lr_irq}
#endif

    msr     spsr, r12 // Restore SPSR

    // We're returning from handling an interrupt, so IME was necessarily 1
    // before the interrupt was triggered.
    mov     r2, #1
    mov     r12, #REG_BASE
    str     r2, [r12, #OFFSET_IME]  // Enable REG_IME

clear_threads_and_exit:

    // After handling all high priority things, unblock any threads that were
    // waiting for this interrupt.

    // r0 = Mask of the IRQ with the highest priority
    // r1 = Address of cothread check function (ARM7)

    // This will preserve r4-r11. We don't care about the other registers.
    push    {lr}

#ifdef ARM9
    bl      cothread_send_irq
#else
    // Jump to the right function to wake up threads. The functions are built in
    // ARM mode.
    adr     lr, check_return
    bx      r1
check_return:
#endif

#ifndef NDEBUG
    // Check user stack canaries. The function is built in ARM mode.
    bl      irqCheckCanaries
#endif

    pop     {lr}

    // Check if preemption is enabled. If so, save the current thread context
    // and switch to the next active thread in the list.

    // Global pre-emption enable setting
    // TODO: We should be able to remove this check
    ldr     r0, =cothread_preemption_enabled
    ldrb    r0, [r0]
    cmp     r0, #0
    moveq   pc, lr

    // Check the mode we are returning to. If we are going to return to
    // undefined mode, we are in a nested interrupt, so we can't change the
    // thread context.
    mrs     r0, spsr
    and     r0, r0, #CPSR_MODE_MASK
    cmp     r0, #CPSR_MODE_UNDEFINED
    moveq   pc, lr

    // Save context of the active thread

    ldr     r0, =cothread_active
    ldr     r0, [r0] // The CPU state is right at the start of the context

    add     r0, #COTHREAD_INFO_CPU_R4_OFFSET // Skip r0-r3 for now
    stmia   r0, {r4-r11}^ // Writeback not allowed in this mode
    add     r0, r0, #(COTHREAD_INFO_CPU_SP_OFFSET - COTHREAD_INFO_CPU_R4_OFFSET) // Skip r12 for now
    stmia   r0, {sp, lr}^ // Save user version of SP and LR
    // We're about to access spsr, which is a banked register, so wait one cycle
    // TODO: Is it really needed, or does the rule only apply to LR, SP, etc?
    nop

    mrs     r1, spsr
    str     r1, [r0, #(COTHREAD_INFO_CPU_CPSR_OFFSET - COTHREAD_INFO_CPU_SP_OFFSET)] // Save cpsr

    // We won't bother returning to the BIOS, so let's pop the registers saved
    // by the BIOS before calling the IRQ dispatcher. This will restore sp_irq
    // to the state it had before handling this IRQ, and we can do whatever we
    // want to exit this IRQ handler.
    pop     {r4-r7, r8, r9} // Load r0-r3, r12, lr

    sub     r0, r0, #COTHREAD_INFO_CPU_SP_OFFSET
    stmia   r0, {r4-r7} // Save r0-r3
    str     r8, [r0, #COTHREAD_INFO_CPU_R12_OFFSET] // Save r12
    sub     r9, r9, #4
    str     r9, [r0, #COTHREAD_INFO_CPU_PC_OFFSET] // Save lr in the pc

    // Now we have saved all the context so we don't need to preserve any
    // register anymore.

    // Switch to system mode manually to enter the next thread without going
    // through the BIOS. Disable interrupts before loading it, the context
    // restore function will enable them again.

    msr     cpsr, #(CPSR_MODE_SYSTEM | CPSR_FLAG_IRQ_DIS)

#ifndef NDEBUG
    // Check stack canaries of the active thread we're interrupting
    ldr     r0, =cothread_active
    ldr     r0, [r0]
    bl      cothread_check_canaries // ARM function
#endif

    // Keep this thread as active because it hasn't yielded, it has been
    // interrupted.
    ldr     r0, =cothread_active
    ldr     r0, [r0]
    bl      cothread_list_active_add_ctx // ARM function

    // Now, load the context of the next thread in the list of active threads
    // and switch to it.
    b       cothread_context_load_next_active_thread


#ifndef NDEBUG

BEGIN_ASM_FUNC irqAllocateCanaries

    mrs     r0, cpsr // Preserve current mode

    // Make room for the canary in the IRQ user stack
    msr     cpsr, #CPSR_MODE_UNDEFINED
    sub     sp, sp, #4

    msr     cpsr, r0 // Restore previous mode

    bx      lr

#endif // NDEBUG

    .pool

    .end
