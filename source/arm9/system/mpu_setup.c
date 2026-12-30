// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2009-2017 Dave Murphy (WinterMute)
// Copyright (C) 2017 fincs
// Copyright (C) 2023-2026 Antonio Niño Díaz

#include <nds/arm9/cp15.h>
#include <nds/memory.h>
#include <nds/system.h>

#include "arm9/system/mpu_internal.h"

// List of MPU regions
// ===================
//
// The base addresses of ITCM and DTCM are defined by the linkerscript.
//
// The base address of ITCM is fixed at 0x00000000, but it is mirrored for 32 MB
// every 32 KB. This means that 0x01000000 is a valid base address.
//
// Num |    Base    |  Size  | System    | Access | Cache | WB | Description
// ====+============+========+===========+========+=======+====+=======================
//   0 | 0x04000000 |  64 MB | All       |  R/W   |   N   | N  | I/O registers and VRAM
// ----+------------+--------+-----------+--------+-------+----+-----------------------
//   1 | 0xFFFF0000 |  64 KB | All       |  RO    |   Y   | N  | System ROM
// ----+------------+--------+-----------+--------+-------+----+-----------------------
//   2 | 0x00000000 |   4 KB | All       |  RO[3] |   N   | N  | Alternate vector base
// ----+------------+--------+-----------+--------+-------+----+-----------------------
//   3 | 0x08000000 | 128 MB | DS, DSd   |  R/W   |   N   | N  | DS Accessory (GBA Cart)
//     | 0x03000000 |   8 MB | DSI, DSId |        |       |    | DSi switchable IWRAM
// ----+------------+--------+-----------+--------+-------+----+-----------------------
//   4 | 0x01FF0000 |  32 KB | All       |  R/W   |   N   | N  | ITCM
// ----+------------+--------+-----------+--------+-------+----+-----------------------
//   5 | 0x02000000 |  16 MB | DS    [1] |  R/W   |   N   | N  | Non-cacheable main RAM
//     | 0x02800000 |   8 MB | DSd       |        |       |    |
//     | 0x0C000000 |  16 MB | DSI       |        |       |    |
//     | 0x0C000000 |  32 MB | DSId      |        |       |    | DSi debugger extended IWRAM
// ----+------------+--------+-----------+--------+-------+----+-----------------------
//   6 | 0x02000000 |   4 MB | DS        |  R/W   |   Y   | Y  | Cacheable main RAM
//     | 0x02000000 |   8 MB | DSd   [2] |        |       |    |
//     | 0x02000000 |  16 MB | DSI, DSId |        |       |    |
// ----+------------+--------+-----------+--------+-------+----+-----------------------
//   7 | 0x02FF4000 |  16 KB | All       |  R/W   |   N   | N  | DTCM
//
// [1]: The size of the main RAM of the DS is 4 MB. This is mirrored up to
// 0x03000000 (4 times in total). The last mirror is often used for
// optimizations that involve accessing the end of main RAM (like the BIOS
// interrupt flags). The other two mirrors aren't used by libnds, but the mirror
// at 0x02400000 is used by some legacy applications built with libnds.
//
// Also, note that this section overlaps with the cacheable main RAM (region 7).
// This is required because the size of the regions must be a power of two (and
// 12 MB isn't a power of two), and regions with a higher index have priority
// over regions with a lower index (so the cacheable region has priority).
//
// It also overlaps with the DTCM region, which has a higher priority than both
// the cacheable and non-cacheable regions. This region is required to disable
// the data cache in DTCM.
//
// [2]: The actual size of the main RAM of the DSi debugger version is 32 MB,
// but it isn't possible to map everything at 0x02000000 because shared WRAM is
// mapped at 0x03000000, so there are only 16 MB available. The last 16 MB of
// the main RAM can only be accessed from their non-cachable mirror. This isn't
// a problem in a regular retail DSi because it has exactly 16 MB of RAM.
//
// [3]: Normally, access to this region is disabled. If the alternate vector
// base is enabled via setVectorBase(), code and data read access is enabled.
// This allows us to detect null pointer access attempts. However, writes are
// always disabled, as the alternate vector base is written to via the ITCM
// mirror at 0x01000000.
//
// In theory, data fetches could be disabled by using a B opcode to jump to
// (readable) ITCM first, but this would have the side effect of marginally
// slowing down IRQ performance.
//
// Legend:
//
//   Access: Data and instruction access permissions (same for privileged and user)
//   Cache: Data and instruction cacheable
//   WB: Write buffer enable
//
//   DS: Regular DS
//   DSd: Debugger DS
//   DSI: Regular DSi
//   DSId: Debugger DSi

void __libnds_mpu_setup(bool is_dsi_mode, bool is_debugger)
{
    // Disable TCM and protection unit
    CP15_SetControl(CP15_CONTROL_ALTERNATE_VECTOR_SELECT | CP15_CONTROL_RESERVED_SBO_MASK);

    // Clear all cache entries
    CP15_FlushICache();
    CP15_FlushDCache();

    // Wait for the write buffer to be empty
    CP15_DrainWriteBuffer();

    // DTCM base is moveable, set it to DTCM_START.
    // DTCM size = 16 KB, not mirrored
    CP15_SetDTCM(DTCM_START | (CP15_TCM_SIZE_16KB << 1));

    // ITCM base is not moveable. Fixed to 0x00000000.
    // ITCM size = 32 KB, mirrored every 32KB up to 32MB
    CP15_SetITCM(0x00000000 | (CP15_TCM_SIZE_32MB << 1));

    // Setup memory regions
    // --------------------

    // IO registers and VRAM
    CP15_SetRegion(REGION_IO_VRAM_REGISTERS,
                   0x04000000 | CP15_REGION_SIZE_64MB | CP15_CONFIG_REGION_ENABLE);

    // System ROM
    CP15_SetRegion(REGION_SYSTEM_ROM,
                   0xFFFF0000 | CP15_REGION_SIZE_64KB | CP15_CONFIG_REGION_ENABLE);

    // Alternate vector base
    CP15_SetRegion(REGION_ALT_VECTORS,
                   0x00000000 | CP15_REGION_SIZE_4KB | CP15_CONFIG_REGION_ENABLE);

    // DTCM
    CP15_SetRegion(REGION_DTCM,
                   DTCM_START | CP15_REGION_SIZE_16KB | CP15_CONFIG_REGION_ENABLE);

    // ITCM
    CP15_SetRegion(REGION_ITCM,
                   ITCM_START | CP15_REGION_SIZE_32KB | CP15_CONFIG_REGION_ENABLE);

    if (is_dsi_mode)
    {
        // DSi mode
        // ========

        if (is_debugger)
        {
            // Non-cacheable main RAM
            CP15_SetRegion(REGION_RAM_UNCACHED,
                           0x0C000000 | CP15_REGION_SIZE_32MB | CP15_CONFIG_REGION_ENABLE);
        }
        else
        {
            // Non-cacheable main RAM
            CP15_SetRegion(REGION_RAM_UNCACHED,
                           0x0C000000 | CP15_REGION_SIZE_16MB | CP15_CONFIG_REGION_ENABLE);
        }

        // DS Accessory (GBA Cart) / DSi switchable IWRAM
        CP15_SetRegion(REGION_SLOT_2_DSI_IWRAM,
                       0x03000000 | CP15_REGION_SIZE_8MB | CP15_CONFIG_REGION_ENABLE);

        // Cacheable main RAM
        CP15_SetRegion(REGION_RAM_CACHED,
                       0x02000000 | CP15_REGION_SIZE_16MB | CP15_CONFIG_REGION_ENABLE);
    }
    else
    {
        // DS mode
        // =======

        // DS Accessory (GBA Cart) / DSi switchable IWRAM
        CP15_SetRegion(REGION_SLOT_2_DSI_IWRAM,
                       0x08000000 | CP15_REGION_SIZE_128MB | CP15_CONFIG_REGION_ENABLE);

        if (is_debugger)
        {
            // Cacheable main RAM
            CP15_SetRegion(REGION_RAM_CACHED,
                           0x02000000 | CP15_REGION_SIZE_8MB | CP15_CONFIG_REGION_ENABLE);

            // Non-cacheable main RAM
            CP15_SetRegion(REGION_RAM_UNCACHED,
                           0x02800000 | CP15_REGION_SIZE_8MB | CP15_CONFIG_REGION_ENABLE);
        }
        else
        {
            // Cacheable main RAM
            CP15_SetRegion(REGION_RAM_CACHED,
                           0x02000000 | CP15_REGION_SIZE_4MB | CP15_CONFIG_REGION_ENABLE);

            // Non-cacheable main RAM
            CP15_SetRegion(REGION_RAM_UNCACHED,
                           0x02000000 | CP15_REGION_SIZE_16MB | CP15_CONFIG_REGION_ENABLE);
        }
    }

    // Write buffer enable for cacheable main RAM
    CP15_SetDataBufferable(CP15_CONFIG_AREA_IS_BUFFERABLE(REGION_RAM_CACHED));

    // Enable data and instruction caches for the system ROM and cacheable main
    // RAM regions.
    const uint32_t cachable_regions =
                CP15_CONFIG_AREA_IS_CACHABLE(REGION_SYSTEM_ROM) |
                CP15_CONFIG_AREA_IS_CACHABLE(REGION_RAM_CACHED);
    CP15_SetDataCachable(cachable_regions);
    CP15_SetInstructionCachable(cachable_regions);

    // Instruction access permission. All regions are RW except for:
    // - System ROM. It's read-only.
    // - Alternate vector base. See note [3].
    // - DTCM. The CPU can´t execute code from here.
    CP15_SetInstructionPermissions(
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_IO_VRAM_REGISTERS) |
            CP15_AREA_ACCESS_PERMISSIONS_PRO_URO(REGION_SYSTEM_ROM) |
            CP15_AREA_ACCESS_PERMISSIONS_PNO_UNO(REGION_ALT_VECTORS) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_SLOT_2_DSI_IWRAM) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_ITCM) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_RAM_UNCACHED) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_RAM_CACHED) |
            CP15_AREA_ACCESS_PERMISSIONS_PNO_UNO(REGION_DTCM));

    // Data access permission. All regions are RW except for:
    // - System ROM. It's read-only.
    // - Alternate vector base. See note [3].
    CP15_SetDataPermissions(
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_IO_VRAM_REGISTERS) |
            CP15_AREA_ACCESS_PERMISSIONS_PRO_URO(REGION_SYSTEM_ROM) |
            CP15_AREA_ACCESS_PERMISSIONS_PNO_UNO(REGION_ALT_VECTORS) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_SLOT_2_DSI_IWRAM) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_ITCM) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_RAM_UNCACHED) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_RAM_CACHED) |
            CP15_AREA_ACCESS_PERMISSIONS_PRW_URW(REGION_DTCM));

    // Enable instruction and data caches, ITCM and DTCM.
    // Note: If you were using the area in main RAM under DTCM for something,
    // this will replace that area by DTCM.
    const uint32_t control =
            CP15_GetControl() |
            CP15_CONTROL_ITCM_ENABLE |
            CP15_CONTROL_DTCM_ENABLE |
            CP15_CONTROL_ICACHE_ENABLE |
            CP15_CONTROL_DCACHE_ENABLE |
            CP15_CONTROL_PROTECTION_UNIT_ENABLE;
    CP15_SetControl(control);
}

// Enables data cache for the DS Slot-2 memory region
void peripheralSlot2EnableCache(bool write_back)
{
    // When running on a DSi there is no Slot-2 memory region
    if (isDSiMode())
        return;

    uint32_t reg;

    // Enable data cache for this region
    reg = CP15_GetDataCachable();
    reg |= CP15_CONFIG_AREA_IS_CACHABLE(REGION_SLOT_2_DSI_IWRAM);
    CP15_SetDataCachable(reg);

    // If write-through is requested there is nothing else to do
    if (!write_back)
        return;

    // Write buffer enable if requested (write-back instead of write-through)
    reg = CP15_GetDataBufferable();
    reg |= CP15_CONFIG_AREA_IS_BUFFERABLE(REGION_SLOT_2_DSI_IWRAM);
    CP15_SetDataBufferable(reg);
}

// Disable data cache for the DS Slot-2 memory region
void peripheralSlot2DisableCache(void)
{
    // When running on a DSi there is no Slot-2 memory region
    if (isDSiMode())
        return;

    uint32_t reg;

    // If write-back is enabled, flush all data cache before disabling it for
    // this region
    reg = CP15_GetDataBufferable();
    if (reg & CP15_CONFIG_AREA_IS_BUFFERABLE(REGION_SLOT_2_DSI_IWRAM))
    {
        // Disable write buffer
        reg &= ~CP15_CONFIG_AREA_IS_BUFFERABLE(REGION_SLOT_2_DSI_IWRAM);
        CP15_SetDataBufferable(reg);

        CP15_CleanAndFlushDCache();
    }

    // Disable data cache
    reg = CP15_GetDataCachable();
    reg &= ~CP15_CONFIG_AREA_IS_CACHABLE(REGION_SLOT_2_DSI_IWRAM);
    CP15_SetDataCachable(reg);
}
