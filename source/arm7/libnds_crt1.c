// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026-2027 Antonio Niño Díaz

#include <nds/bios.h>
#include <nds/nwram.h>
#include <nds/system.h>
#include <nds/memory.h>

#include "common/libnds_internal.h"

__attribute__((noreturn))
void __libnds_crt2(bool is_dsi_mode, bool is_debugger_unit);

// Important: Anything in the crt1 section must only use things from the
// crt1 until the ARM7 binary is relocated.
#define CRT1_CODE __attribute__((__section__(".crt1.text." __FILE__ "." LIBNDS_STRINGIFY(__LINE__))))

__attribute__((always_inline))
static inline bool CRT1_CODE(is_in_vram_or_wram)(const char *ptr)
{
    uintptr_t addr = (uintptr_t)ptr;

    uintptr_t vram_base = (uintptr_t)VRAM;
    uintptr_t vram_end = vram_base + (256 * 1024); // VRAM C and D

    if ((addr >= vram_base) && (addr < vram_end))
        return true;

    extern char __iwram_start[];
    extern char __iwram_top[];

    uintptr_t wram_base = (uintptr_t)__iwram_start;
    uintptr_t wram_end = (uintptr_t)__iwram_top;

    if ((addr >= wram_base) && (addr < wram_end))
        return true;

    return false;
}

__attribute__((always_inline))
static inline void CRT1_CODE(crt1_memcpy_32)(char *dst, const char *src, size_t size)
{
    const uint32_t *s = (const uint32_t *)src;
    uint32_t *d = (uint32_t *)dst;

    size = (size + 3) & ~3; // Round up to 32 bits

    while (size != 0)
    {
        *d++ = *s++;
        size -= 4;
    }
}

__attribute__((noreturn))
void CRT1_CODE(__libnds_crt1)(void)
{
    bool is_debugger_unit, is_dsi_mode;
    bool running_from_main_ram;

    extern char __arm7_lma__[];
    running_from_main_ram = !is_in_vram_or_wram(__arm7_lma__);

    // Synchronize with the ARM9
    // -------------------------

    // The ARM7 doesn't have a cache so we can use the address at the main RAM
    // mirror rather than the DSi uncached mirror.
    volatile __TransferRegion *ipc = __transferRegionCrt0(false);

    while (ipc->crt0Magic != CRT0_MAGIC)
        swiDelay(10);

    while ((ipc->crt0Sync & CRT0_ARM9_DSI_DEBUGGER_FLAGS_READY) == 0)
        swiDelay(10);

    is_debugger_unit = ipc->crt0Sync & CRT0_ARM9_IS_DEBUGGER;
    is_dsi_mode = ipc->crt0Sync & CRT0_ARM9_IS_DSI_MODE;

    // The final handshake with the ARM9 is done later

    // Setup NWRAM
    // -----------

    if (is_dsi_mode)
    {
        if (running_from_main_ram)
        {
            //REG_SCFG_EXT = __DSiHeader->scfg_ext_mask;

            REG_SCFG_EXT |= SCFG_EXT_MBK_RAM | SCFG_EXT_SCFG_MBK_REG;
            REG_SCFG_CLK |= SCFG_CLK_NWRAM;

            // Allow access to all MBK registers
            REG_MBK9 = __DSiHeader->mbk9_wramcnt_setting;

            REG_MBK6 = __DSiHeader->arm7_mbk_setting[0];
            REG_MBK7 = __DSiHeader->arm7_mbk_setting[1];
            REG_MBK8 = __DSiHeader->arm7_mbk_setting[2];

            COMPILER_MEMORY_BARRIER();
        }

        ipc->crt0Sync |= CRT0_ARM7_MBK_SCFG_READY;

        while ((ipc->crt0Sync & CRT0_ARM9_MBK_SCFG_READY) == 0)
            swiDelay(10);
    }

    // Block DSi features when booting from VRAM or WRAM
    // -------------------------------------------------

    if (!running_from_main_ram)
        is_dsi_mode = false;

    // Copy ARM7 binary from LMA to VMA (Main RAM to WRAM)
    // ---------------------------------------------------

    // This is only needed if the binary isn't in WRAM or VRAM. If the code is
    // running from WRAM or VRAM already we shouldn't assume that NWRAM is
    // available, so we pretend we're in DS mode.

    if (running_from_main_ram)
    {
        extern char __arm7_start__[];
        extern char __arm7_size__[];
        // Don't use memcpy(), it hasn't been loaded yet!
        crt1_memcpy_32(__arm7_start__, __arm7_lma__, (size_t)__arm7_size__);
    }

    // Continue initializing the ARM7 from its final destination (WRAM or VRAM)
    // ------------------------------------------------------------------------

    __libnds_crt2(is_dsi_mode, is_debugger_unit);
}
