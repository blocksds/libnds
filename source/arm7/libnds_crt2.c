// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2009-2017 Dave Murphy (WinterMute)
// Copyright (C) 2017 fincs
// Copyright (C) 2023-2027 Antonio Niño Díaz

#include <stdlib.h>
#include <string.h>

#include <nds/bios.h>
#include <nds/system.h>
#include <nds/memory.h>

#include "common/cothread/threads.h"
#include "common/libnds_internal.h"

bool __dsimode;
bool __debugger_unit;

// VRAM and IWRAM linkerscripts don't use TWL sections, so let the crt0 tell
// __libnds_crt2() if they are needed or not.
__attribute__((noreturn))
void __libnds_crt2(bool is_dsi_mode, bool is_debugger_unit)
{
    // Clear BSS section
    // -----------------

    extern char __bss_start__[];
    extern char __bss_size__[];
    memset(__bss_start__, 0, (size_t)__bss_size__);

    // Save DSi mode and debugger flags to RAM after clearing BSS
    // ----------------------------------------------------------

    __debugger_unit = is_debugger_unit;
    __dsimode = is_dsi_mode;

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

    // The ARM7 doesn't have a cache so we can use the address at the main RAM
    // mirror rather than the DSi uncached mirror.
    volatile __TransferRegion *ipc = __transferRegionCrt0(false);

    // Tell the ARM9 that we are ready to enter main().
    ipc->crt0Sync |= CRT0_ARM7_FULLY_SETUP;

    // Wait until the ARM9 has allows the ARM7 to enter main().
    while ((ipc->crt0Sync & CRT0_ARM9_FULLY_SETUP) == 0)
        swiDelay(10);

    // Start the thread scheduler
    // --------------------------

    // We need to do some additional initialization, but that needs to happen
    // after a valid thread context is setup. Check cothread_start() for more
    // information.

    // Start thread scheduler. It mustn't return.
    cothread_start(0, NULL);
}
