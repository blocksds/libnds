// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2009-2017 Dave Murphy (WinterMute)
// Copyright (C) 2017 fincs
// Copyright (C) 2023-2027 Antonio Niño Díaz

#include <stdlib.h>
#include <string.h>

#include <nds/arm9/cp15.h>
#include <nds/arm9/video.h>
#include <nds/bios.h>
#include <nds/cothread.h>
#include <nds/ipc.h>
#include <nds/memory.h>
#include <nds/system.h>

#include "arm9/system/initSystem.h"
#include "arm9/system/mpu_internal.h"
#include "arm9/system/mpu_setup.h"
#include "common/cothread/threads.h"

bool __dsimode;
bool __debugger_unit;

typedef struct
{
    uintptr_t mask;
    uintptr_t cached_base;
    uintptr_t uncached_base;
}
masks_t;

// Masks that correspond to the current DS model
static const masks_t *current_model_masks;

static const masks_t dsmasks =
{
    .mask = 0x003FFFFF,
    .cached_base = 0x02000000,
    .uncached_base = 0x02C00000,
};

static const masks_t debugmasks =
{
    .mask = 0x007FFFFF,
    .cached_base = 0x02000000,
    .uncached_base = 0x02800000,
};

static const masks_t dsimasks =
{
    .mask = 0x00FFFFFF,
    .cached_base = 0x02000000,
    .uncached_base = 0x0C000000,
};

// Returns a cached mirror of an address.
void *memCached(void *address)
{
    uintptr_t v = (uintptr_t)address;

    v &= current_model_masks->mask;
    v |= current_model_masks->cached_base;

    return (void *)v;
}

// Returns an uncached mirror of an address.
void *memUncached(void *address)
{
    uintptr_t v = (uintptr_t)address;

    v &= current_model_masks->mask;
    v |= current_model_masks->uncached_base;

    return (void *)v;
}

// This function is only needed during startup because we haven't set the value
// of the variable __dsimode.
ARM_CODE __attribute__((always_inline))
static inline bool startup_detect_dsi(void)
{
    // Shift bit 31 of SCFG_EXT9 to bit 0.
    //
    // - If this bit is 0, that means that SCFG_A9ROM is also 0, thus the result
    //   will be 0 (no TWL features).
    //
    // - If this bit is 1, that means that SCFG_A9ROM can be 0-3, but with the
    //   OR it will either be 1 (TWL features) or 3 (no TWL features).
    //
    // This check is used because the application might be running in a context
    // where the upper DSi BIOS isn't locked, making SCFG_A9ROM return 0, but it
    // is a different case than it returning 0 due to the console being a DS, or
    // a DSi with locked SCFG.

    return REG_SCFG_ROM | (REG_SCFG_EXT >> 31);
}

ARM_CODE __attribute__((always_inline))
static inline bool detect_dsi_debugger(void)
{
    // Set RAM size to 32 MB. This will turn the memory from 0x0D000000 to
    // 0x0DFFFFFF into open bus in the case of a retail DSi unit, and into
    // additional 16 MB of RAM in a debugger DSi unit.
    REG_SCFG_EXT |= SCFG_EXT_RAM_DEBUG | SCFG_EXT_RAM_TWL;

    // In order to detect if there are 16 MB of RAM or open bus, we write two
    // different values to 0x0DFFFFFA and try to read them back. If they match,
    // the memory is present. If not, it's open bus.
    volatile uint8_t *ptr = (volatile uint8_t *)0x0DFFFFFA;

    *ptr = 0x55;
    if (*ptr == 0x55)
    {
        *ptr = 0xAA;
        if (*ptr == 0xAA)
        {
            // The memory is present, this is a debugger DSi. Keep the 32 MB
            // mapped.
            return true;
        }
    }

    // The values don't match, so this is a retail DSi. reduce the amount of
    // RAM to 16 MB.
    REG_SCFG_EXT &= ~SCFG_EXT_RAM_DEBUG;

    return false;
}

__attribute__((noinline)) // Don't let it be inlined so that it stays as Thumb
static void processArgv(char *heap_start)
{
    // Struct documented here: https://devkitpro.org/wiki/Homebrew_Menu

    __system_argv->argc = 0;
    __system_argv->argv = NULL;

    if (__system_argv->argvMagic != ARGV_MAGIC)
    {
        __system_argv->endARGV = NULL;
        return;
    }

    // The command line is provided as a NUL-terminated string, and we don't
    // really know where it's located. Copy it from its current location to the
    // start of the heap before we setup anything else to preserve it.

    char *old_location = __system_argv->commandLine;
    char *new_location = heap_start;

    __system_argv->commandLine = new_location;

    memmove(new_location, old_location, __system_argv->length);

    // Split the string into multiple strings as expected by main()

    // When this point is reached:
    //
    //   argvMagic:   ARGV_MAGIC
    //   commandLine: A copy of the command line string, copied to the heap base.
    //   length:      Length of the command line.
    //   argc:        0
    //   argv:        NULL
    //   endARGV:     NULL
    //
    // It should fill the last three values. The `argv` pointer array must be placed
    // right after the command line string in the heap. The first free address
    // after `argv` must be placed in `endARGV`. The new start of the heap will be
    // located at that address.

    char *p = __system_argv->commandLine;
    size_t len = __system_argv->length;

    // Make sure that the last argument has a NULL terminator.
    if (p[len - 1] != '\0')
        p[len] = '\0';
    else
        len--;

    char *end = p + len;

    // Get the first available address in the heap aligned to the size of a
    // pointer. `argv` will be placed there.
    size_t free_heap_base = (uintptr_t)p + len;
    size_t alignment = sizeof(char **);
    free_heap_base = (free_heap_base + alignment) & ~(alignment - 1);
    char **argv = (char **)free_heap_base;

    int argc = 0;

    while (p < end)
    {
        // This is either the start of a string or a NULL terminator. If there
        // are no arguments, allocate a NULL pointer anyway just in case.
        argv[argc++] = p;

        // Search end of the string
        while (*p != '\0')
            p++;

        // Move to start of next string
        p++;
    }

    __system_argv->argv = argv;
    __system_argv->argc = argc;
    __system_argv->endARGV = &argv[argc]; // Address after the end of argv
}

ARM_CODE __attribute__((noreturn))
void __libnds_crt1(void)
{
    // Get information about the current console
    // -----------------------------------------

    // Right now we should avoid using the stack as much as possible because
    // it's setup at the top of VRAM_A, so let's use the start of VRAM_A as
    // temporary storage until the proper stacks are setup (they need DTCM to be
    // enabled). All the "variables" defined here will be stored in proper
    // variables in bss when enough of the system is setup.

    volatile uint32_t *vram_a = (volatile uint32_t *)VRAM_A;

#define is_dsi_mode     vram_a[0]
#define is_debugger     vram_a[1]
#define cached_ram_end  vram_a[2]
#define masks           vram_a[3]

    is_dsi_mode = startup_detect_dsi();

    if (is_dsi_mode)
    {
        // The debugger model is detected by checking the RAM size.
        is_debugger = detect_dsi_debugger();

        cached_ram_end = 0x03000000; // The end is after 16 MB even on a debugger
        masks = (uint32_t)&dsimasks;
    }
    else
    {
        // This SWI only works in DS mode while the cache is off.
        is_debugger = swiIsDebugger();

        if (is_debugger)
        {
            cached_ram_end = 0x02800000;
            masks = (uint32_t)&debugmasks;
        }
        else
        {
            cached_ram_end = 0x02400000;
            masks = (uint32_t)&dsmasks;
        }
    }

    // Setup MPU
    // ---------

    __libnds_mpu_setup(is_dsi_mode, is_debugger);

    // Setup the actual stacks
    // -----------------------

    // Now that DTCM is enabled we can setup stack pointers properly
    libndsStacksSetup();

    // Synchronize with ARM7
    // ---------------------

    {
ipc_sync_retry:

        int countdown;

        REG_IPC_SYNC = 0x8 << 8;

        countdown = 1000;
        while ((REG_IPC_SYNC & 0xF) != 0x9)
        {
            countdown--;
            if (countdown == 0)
                goto ipc_sync_retry;
            swiDelay(10);
        }

        REG_IPC_SYNC = 0xA << 8;

        countdown = 1000;
        while ((REG_IPC_SYNC & 0xF) != 0xB)
        {
            countdown--;
            if (countdown == 0)
                goto ipc_sync_retry;
            swiDelay(10);
        }
    }

    // Send DSi mode and debugger unit flags to the ARM7 (bit 0 is debugger
    // flag, bit 1 is DSi mode flag)
    REG_IPC_SYNC = (is_dsi_mode << 9) | (is_debugger << 8);

    if (is_dsi_mode)
    {
        while ((REG_IPC_SYNC & 0xF) != 0xF)
            swiDelay(10);

        *(uint32_t *)REG_MBK1 = ((uint32_t *)__DSiHeader->global_mbk_setting)[0];
        *(uint32_t *)REG_MBK2 = ((uint32_t *)__DSiHeader->global_mbk_setting)[1];
        *(uint32_t *)REG_MBK3 = ((uint32_t *)__DSiHeader->global_mbk_setting)[2];
        *(uint32_t *)REG_MBK4 = ((uint32_t *)__DSiHeader->global_mbk_setting)[3];
        *(uint32_t *)REG_MBK5 = ((uint32_t *)__DSiHeader->global_mbk_setting)[4];

        REG_MBK6 = __DSiHeader->arm9_mbk_setting[0];
        REG_MBK7 = __DSiHeader->arm9_mbk_setting[1];
        REG_MBK8 = __DSiHeader->arm9_mbk_setting[2];

        COMPILER_MEMORY_BARRIER();

        REG_IPC_SYNC = 0xF << 8;
    }

    // Wait until ARM7 sends 0x7 to know it is ready to enter main()
    while ((REG_IPC_SYNC & 0xF) != 0x7);

    // Send 0x7 to the ARM7 allow it to enter main(). 0x7 will always be a
    // different value than the one we sent before (0 to 3), so we can always
    // tell if the value in the register has changed.
    REG_IPC_SYNC = 0x7 << 8;

    // Load code and data sections
    // ---------------------------

    // Copy ITCM from LMA to VMA
    extern char __itcm_lma[];
    extern char __itcm_start[];
    extern char __itcm_size[];
    memcpy(__itcm_start, __itcm_lma, (size_t)__itcm_size);

    // Copy DTCM from LMA to VMA
    extern char __dtcm_lma[];
    extern char __dtcm_data_start[];
    extern char __dtcm_size[];
    memcpy(__dtcm_data_start, __dtcm_lma, (size_t)__dtcm_size);

    // Determine the start of the heap
    extern char __end__[];     // DS mode
    extern char __twl_end__[]; // DSi mode
    char *heap_start;
    if (is_dsi_mode)
        heap_start = __twl_end__;
    else
        heap_start = __end__;

    // Clear BSS section
    extern char __bss_start__[];
    extern char __bss_size__[];
    memset(__bss_start__, 0, (size_t)__bss_size__);

    // Clear SBSS section
    extern char __sbss_start__[];
    extern char __sbss_size[];
    memset(__sbss_start__, 0, (size_t)__sbss_size);

    if (is_dsi_mode)
    {
        // Copy TWL area (ARM9i section) from LMA to VMA
        volatile uint32_t *ptr = (uint32_t *)0x02FFE1C8; // Get ARM9i LMA from header
        void *arm9i_lma = (void*)*ptr;

        extern char __arm9i_start__[];
        extern char __arm9i_size__[];
        memcpy(__arm9i_start__, arm9i_lma, (size_t)__arm9i_size__);

        // Clear TWL BSS section
        extern char __twl_bss_start__[];
        extern char __twl_bss_size__[];
        memset(__twl_bss_start__, 0, (size_t)__twl_bss_size__);
    }

    // Check and process argv
    // ----------------------

    processArgv(heap_start);

    // Flush caches
    // ------------

    // The instructions above, write data to RAM areas that are backed up by a
    // cache flush all the written data to RAM.
    //
    // This is needed especially for the arm9i binary on a DSi, since it could
    // contain data sections that could be not available right at the start of
    // the program since they're still in cache
    CP15_CleanAndFlushDCache();
    CP15_FlushICache();

    // Setup heap limits
    // -----------------

    extern char *fake_heap_start;
    extern char *fake_heap_end;

    // argv is passed to homebrew programs in an address at the end of main RAM
    // (__system_argv). This is parsed, turned into an array of strings, and
    // copied to the start of the heap by processArgv().
    //
    // The heap must start after this. If a valid argv has been found, libnds
    // will have set __system_argv.endARGV to the end of the memory used by
    // argv, so we set fake_heap_start to that address.
    //
    // If no valid argv is found, the endARGV pointer is zero. In that case, the
    // heap starts at __end__ or __twl_end__.

    if (__system_argv->endARGV == NULL)
        fake_heap_start = heap_start;
    else
        fake_heap_start = (char *)(__system_argv->endARGV);

    // The heap end is located at the end of main RAM, minus the space
    // reserved at for libnds (48 KB, or 0xC000).
    fake_heap_end = (char *)(cached_ram_end - 0xC000);

    // Save DSi mode and other flags
    // -----------------------------

    __dsimode = is_dsi_mode;
    __debugger_unit = is_debugger;
    current_model_masks = (const masks_t *)masks;

    // Initialize ARM9 hardware
    // ------------------------

    initSystem();

    // Start the thread scheduler
    // --------------------------

    // We need to do some additional initialization, but that needs to happen
    // after a valid thread context is setup. Check cothread_start() for more
    // information.

    // This function must never return
    cothread_start(__system_argv->argc, __system_argv->argv);
}
