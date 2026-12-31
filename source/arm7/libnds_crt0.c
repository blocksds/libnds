// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2009-2017 Dave Murphy (WinterMute)
// Copyright (C) 2017 fincs
// Copyright (C) 2023-2026 Antonio Niño Díaz

#include <stdlib.h>
#include <string.h>

#include <nds/ipc.h>
#include <nds/system.h>
#include <nds/memory.h>

#include "common/cothread/threads.h"

bool __dsimode;
bool __debugger_unit;

// VRAM and IWRAM linkerscripts don't use TWL sections, so let the crt0 tell
// __libnds_crt0() if they are needed or not.
ARM_CODE __attribute__((noreturn))
void __libnds_crt0(bool load_twl_sections)
{
    // Clear BSS section
    // -----------------

    extern char __bss_start__[];
    extern char __bss_size__[];
    memset(__bss_start__, 0, (size_t)__bss_size__);

    // Synchronize with the ARM9
    // -------------------------

    while ((REG_IPC_SYNC & 0xF) != 0x0); // Wait until ARM9 sends 0x0
    REG_IPC_SYNC = 0x9 << 8; // Send 0x9 to the ARM9
    while ((REG_IPC_SYNC & 0xF) != 0xA); // Wait until ARM9 sends 0xA
    REG_IPC_SYNC = 0xB << 8; // Send 0xB to the ARM9
    while ((REG_IPC_SYNC & 0xF) != 0xC); // Wait until ARM9 sends 0xC
    REG_IPC_SYNC = 0xD << 8; // Send 0xD to the ARM9

    // Wait until the ARM9 changes the previously sent 0xC. In place of that
    // 0xC, it will send the result of reading SCFG_A9ROM

    uint8_t arm9_flags;
    while (1)
    {
        arm9_flags = REG_IPC_SYNC & 0xF;
        if (arm9_flags != 0xC)
            break;
    }

    // The final handshake with the ARM9 is done at the end of __libnds_crt0()

    __debugger_unit = arm9_flags & BIT(0);

    // If TWL sections aren't loaded, block DSi features
    if (load_twl_sections && (arm9_flags & BIT(1)))
        __dsimode = true;
    else
        __dsimode = false;

    // Before letting the ARM9 complete its setup, load twl sections
    // -------------------------------------------------------------

    if (__dsimode)
    {
         // Copy TWL area (ARM7i section) from LMA to VMA
        volatile uint32_t *ptr = (uint32_t *)0x02FFE1D8; // Get ARM7i LMA from header
        void *arm7i_lma = (void*)*ptr;

        extern char __arm7i_start__[];
        extern char __arm7i_size__[];
        memcpy(__arm7i_start__, arm7i_lma, (size_t)__arm7i_size__);

        // Clear TWL BSS section
        extern char __twl_bss_start__[];
        extern char __twl_bss_size__[];
        memset(__twl_bss_start__, 0, (size_t)__twl_bss_size__);
    }

    // Setup heap limits
    // -----------------

    extern char *fake_heap_start;
    extern char *fake_heap_end;

    // In DS mode, the heap is located in WRAM. In DSi mode, in NWRAM.
    if (__dsimode)
    {
        extern char __twl_end__[];
        extern char __twl_iwram_top[];

        fake_heap_start = __twl_end__;
        fake_heap_end = __twl_iwram_top; // End of NWRAM
    }
    else
    {
        extern char __end__[];
        extern char __iwram_top[];

        fake_heap_start = __end__;
        fake_heap_end = __iwram_top; // End of WRAM
    }

    // Check device list
    // -----------------

    // Checks if the argv struct has been passed to the application. If not,
    // it constructs one from the device list (if any). We need to do this
    // before the ARM9 can process the argv struct.
    void check_device_list(void);
    check_device_list();

    // Tell the ARM9 we're fully setup
    // -------------------------------

    // Send 0x7 to the ARM9 to tell it that we are ready to enter main().
    REG_IPC_SYNC = 0x7 << 8;

    // Wait until the ARM9 has read our message and it sends 0x7 to allow us
    // to enter main().
    while ((REG_IPC_SYNC & 0xF) != 0x7);

    // Start the thread sccheduler
    // ---------------------------

    // We need to do some additional initialization, but that needs to happen
    // after a valid thread context is setup. Check cothread_start() for more
    // information.

    // Start thread scheduler. It mustn't return.
    cothread_start(0, NULL);
}
