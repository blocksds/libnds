// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2009-2017 Dave Murphy (WinterMute)
// Copyright (C) 2017 fincs
// Copyright (C) 2023 Antonio Niño Díaz

#include <nds/arm9/cp15_asm.h>
#include <nds/asminc.h>

#include "mpu_internal.h"

    .syntax  unified
    .arch    armv5te
    .cpu     arm946e-s

    .arm


// This macro sets the zero flag to 1 when running on a DSi; otherwise 0.
// It uses the already set up __dsimode global variable
.macro IS_DSI reg
    ldr     \reg, =__dsimode
    ldrb    \reg, [\reg]

    cmp     \reg, #0x1
.endm


// Disables the MPU being careful to disable the instruction and data caches
// correctly.
BEGIN_ASM_FUNC CP15_MPUDisable

    // Preserve LR in a callee-saved register
    mov     r8, lr

    // Flush data cache
    bl      CP15_CleanAndFlushDCache

    // Disable data cache
    mrc     CP15_REG1_CONTROL_REGISTER(r0)
    bic     r0, r0, CP15_CONTROL_DCACHE_ENABLE
    mcr     CP15_REG1_CONTROL_REGISTER(r0)

    // Invalidate data cache
    bl      CP15_FlushDCache

    // Disable instruction cache (after the data cache so that the data cache
    // disable is faster).
    mrc     CP15_REG1_CONTROL_REGISTER(r0)
    bic     r0, r0, CP15_CONTROL_ICACHE_ENABLE
    mcr     CP15_REG1_CONTROL_REGISTER(r0)

    // Invalidate instruction cache
    bl      CP15_FlushICache

    // Disable MPU
    mrc     CP15_REG1_CONTROL_REGISTER(r0)
    bic     r0, r0, CP15_CONTROL_PROTECTION_UNIT_ENABLE
    mcr     CP15_REG1_CONTROL_REGISTER(r0)

    mov     lr, r8
    bx      lr


// Jumps to a location behind DTCM (r0) by first disabling DTCM.
BEGIN_ASM_FUNC __libnds_mpu_jump_past_dtcm
    mov     lr, r0

    // Disable interrupts (REG_IME = 0)
    mov     r0, #0x4000000
    str     r0, [r0, #0x208]

    // Disable DTCM - this makes the stack state invalid!
    mrc     CP15_REG1_CONTROL_REGISTER(r0)
    bic     r0, r0, CP15_CONTROL_DTCM_ENABLE
    mcr     CP15_REG1_CONTROL_REGISTER(r0)

    // Set stacks so that push/pop calls do not immediately
    // corrupt the boot stub.
    ldr     r2, =0x2FF4000
    mov     r1, #0x12       // Switch to IRQ Mode
    msr     cpsr, r1
    mov     sp, r2          // Set IRQ stack

    sub     r2, r2, #0x100
    mov     r1, #0x13       // Switch to SVC Mode
    msr     cpsr, r1
    mov     sp, r2          // Set SVC stack

    mov     r1, #0x1F       // Switch to System Mode
    msr     cpsr, r1
    sub     sp, r2, #0x100  // Set user stack

    bx      lr


// Enables data cache for the DS slot-2 memory region
BEGIN_ASM_FUNC peripheralSlot2EnableCache

    // When running on a DSi there is no slot-2 memory region, just return
    IS_DSI  r1
    bxeq    lr

    // Enable data cache for this region
    mrc     CP15_REG2_DATA_CACHE_CONFIG(r1)
    orr     r1, CP15_CONFIG_AREA_IS_CACHABLE(REGION_SLOT_2_DSI_IWRAM)
    mcr     CP15_REG2_DATA_CACHE_CONFIG(r1)

    // If write-through is requested there is nothing else to do
    tst     r0, r0
    bxeq    lr

    // Write buffer enable if requested (write-back instead of write-through)
    mrc     CP15_REG3_WRITE_BUFFER_CONTROL(r1)
    orr     r1, CP15_CONFIG_AREA_IS_BUFFERABLE(REGION_SLOT_2_DSI_IWRAM)
    mcr     CP15_REG3_WRITE_BUFFER_CONTROL(r1)

    bx      lr

// Disable data cache for the DS slot-2 memory region
BEGIN_ASM_FUNC peripheralSlot2DisableCache

    // When running on a DSi there is no slot-2 memory region, just return
    IS_DSI  r1
    bxeq    lr

    // If write-back is enabled, flush all data cache before disabling it for
    // this region
    mrc     CP15_REG3_WRITE_BUFFER_CONTROL(r0)
    tst     r0, CP15_CONFIG_AREA_IS_BUFFERABLE(REGION_SLOT_2_DSI_IWRAM)
    beq     .write_through

    // Disable write buffer
    bic     r0, CP15_CONFIG_AREA_IS_BUFFERABLE(REGION_SLOT_2_DSI_IWRAM)
    mcr     CP15_REG3_WRITE_BUFFER_CONTROL(r0)

    push    {lr}
    bl      CP15_CleanAndFlushDCache
    pop     {lr}
.write_through:

    // Disable data cache
    mrc     CP15_REG2_DATA_CACHE_CONFIG(r0)
    bic     r0, CP15_CONFIG_AREA_IS_CACHABLE(REGION_SLOT_2_DSI_IWRAM)
    mcr     CP15_REG2_DATA_CACHE_CONFIG(r0)
    bx      lr


BEGIN_ASM_FUNC libndsStacksSetup

    // Setup stacks

    mov     r0, #0x12       // Switch to IRQ Mode
    msr     cpsr, r0
    ldr     sp, =__sp_irq   // Set IRQ stack

    mov     r0, #0x1B       // Switch to Undefined Mode
    msr     cpsr, r0
    ldr     lr, =#0xEFCDAB98   // Set a known value to make debugging easier
    ldr     sp, =__sp_irq_user // Set stack used for IRQ user handlers

    mov     r0, #0x13       // Switch to SVC Mode
    msr     cpsr, r0
    ldr     sp, =__sp_svc   // Set SVC stack

    mov     r0, #0x1F       // Switch to System Mode
    msr     cpsr, r0
    ldr     sp, =__sp_usr   // Set user stack
mov r11, r11
    bx      lr
