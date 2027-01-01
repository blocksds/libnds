/*------------------------------------------------------------------------/
/  Low level disk I/O module SKELETON for FatFs                           /
/-------------------------------------------------------------------------/
/
/ Copyright (C) 2019, ChaN, all right reserved.
/ Copyright (C) 2023-2026, Antonio Niño Díaz, all right reserved.
/
/ FatFs module is an open source software. Redistribution and use of FatFs in
/ source and binary forms, with or without modification, are permitted provided
/ that the following condition is met:
/
/ 1. Redistributions of source code must retain the above copyright notice,
/    this condition and the following disclaimer.
/
/ This software is provided by the copyright holder and contributors "AS IS"
/ and any warranties related to this software are DISCLAIMED.
/ The copyright owner or contributors be NOT LIABLE for any damages caused
/ by use of this software.
/
/----------------------------------------------------------------------------*/

//-----------------------------------------------------------------------
// If a working storage control module is available, it should be
// attached to the FatFs via a glue function rather than modifying it.
// This is an example of glue functions to attach various exsisting
// storage control modules to the FatFs module with a defined API.
//-----------------------------------------------------------------------

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <aeabi.h>
#include <nds/arm9/cache.h>
#include <nds/arm9/dldi.h>
#include <nds/arm9/sassert.h>
#include <nds/arm9/sdmmc.h>
#include <nds/interrupts.h>
#include <nds/cothread.h>
#include <nds/memory.h>
#include <nds/system.h>

#include "../fatfs_helpers.h"

#include "ff.h"     // Obtains integer types
#include "diskio.h" // Declarations of disk functions
#include "cache.h"

// Definitions of physical drive number for each drive
#define DEV_DLDI    0x00 // DLDI driver (flashcard)
#define DEV_SD      0x01 // SD slot of the DSi
#define DEV_NAND    0x02 // NAND of the DSi

#define DEV_MAX     0x02

// Debugging defines.
// #define DISABLE_DIRECT_READS
// #define DISABLE_DIRECT_WRITES
// #define FORCE_CACHE_ALL
// #define FORCE_CACHE_NONE

// NOTE: The clearStatus() function of DISC_INTERFACE isn't used in libfat, so
// it isn't needed here either.

static bool fs_initialized[FF_VOLUMES];
static const DISC_INTERFACE *fs_io[FF_VOLUMES];
// All drives use the same temporary storage, returned by cache_sector_borrow(),
// so we need a global lock for it. Also, we need a lock for DLDI in the ARM9,
// so this lock has that double purpose.
static comutex_t fs_io_mutex;

#if FF_MAX_SS != FF_MIN_SS
#error "This file assumes that the sector size is always the same".
#endif

static const DISC_INTERFACE *get_disk_interface(BYTE pdrv)
{
    const DISC_INTERFACE *io = NULL;
    switch (pdrv)
    {
        case DEV_NAND:
            io = get_io_dsinand();
            break;
        case DEV_SD:
            io = get_io_dsisd();
            break;
        case DEV_DLDI:
            io = dldiGetInternal();
            break;
    }
    return io;
}

//-----------------------------------------------------------------------
// Get Drive Status
//-----------------------------------------------------------------------

// pdrv: Physical drive nmuber to identify the drive
DSTATUS disk_status(BYTE pdrv)
{
    if (pdrv > DEV_MAX)
        return STA_NOINIT;

    const DISC_INTERFACE *io = get_disk_interface(pdrv);
    if (!io)
        return STA_NOINIT;

    DSTATUS result = 0;

    switch (pdrv)
    {
        case DEV_NAND:
            result = nand_GetDiskStatus();
            break;
        case DEV_SD:
            result = sdmmc_GetDiskStatus();
            break;
    }

    result |= (io->features & FEATURE_MEDIUM_CANREAD)
        ? ((io->features & FEATURE_MEDIUM_CANWRITE) ? 0 : STA_PROTECT)
        : STA_NODISK;

    result |= fs_initialized[pdrv] ? 0 : STA_NOINIT;

    return result;
}

void TWL_FUNC(libnds_diskDeinitSdDevice)(void)
{
    if (fs_initialized[DEV_SD])
    {
        fs_initialized[DEV_SD] = false;
        cache_sector_invalidate(DEV_SD, 0, -1);
    }
}

//-----------------------------------------------------------------------
// Initialize a Drive
//-----------------------------------------------------------------------

// pdrv: Physical drive nmuber to identify the drive
DSTATUS disk_initialize(BYTE pdrv)
{
    if (pdrv > DEV_MAX)
        return STA_NOINIT;

    // TODO: Should we fail if the device has been initialized, or succeed?
    if (fs_initialized[pdrv])
        return 0;

    const DISC_INTERFACE *io = get_disk_interface(pdrv);

    if (!io)
        return STA_NODISK;

    if (!(io->features & FEATURE_MEDIUM_CANREAD))
        return STA_NOINIT | STA_NODISK;

    if (!io->startup())
        return STA_NOINIT;

    if (!io->isInserted())
        return STA_NODISK;

    fs_io[pdrv] = io;
    fs_initialized[pdrv] = true;
    comutex_init(&fs_io_mutex);

    return disk_status(pdrv);
}

#define IS_WORD_ALIGNED(buff) (!(((uintptr_t) (buff)) & 0x03))

//-----------------------------------------------------------------------
// Read Sector(s)
//-----------------------------------------------------------------------

// pdrv:   Physical drive nmuber to identify the drive
// buff:   Data buffer to store read data
// sector: Start sector in LBA
// count:  Number of sectors to read
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
#if defined(FORCE_CACHE_NONE)
    bool cacheable = false;
#elif defined(FORCE_CACHE_ALL)
    bool cacheable = true;
#else
    bool cacheable = (pdrv & 0x80);
#endif
    pdrv &= 0x7F;

    if (pdrv > DEV_MAX)
        return RES_NOTRDY;

    if (!fs_initialized[pdrv])
        return RES_NOTRDY;

    comutex_acquire(&fs_io_mutex);

    DRESULT ret = 0;

    switch (pdrv)
    {
        case DEV_DLDI:
        case DEV_SD:
        case DEV_NAND:
        {
            const DISC_INTERFACE *io = fs_io[pdrv];

#ifndef DISABLE_DIRECT_READS
            // The DSi SD driver supports unaligned buffers; we cannot make
            // the same guarantee for DLDI in practice.
            if (!cacheable && memBufferIsInMainRam(buff, count << 9)
                && (pdrv == DEV_SD || IS_WORD_ALIGNED(buff)))
            {
                if (!io->readSectors(sector, count, buff))
                    ret = RES_ERROR;
                else
                    ret = RES_OK;

                break;
            }
#endif

            if (!cacheable)
            {
                void *cache = cache_sector_borrow();

                while (count > 0)
                {
                    if (!io->readSectors(sector, 1, cache))
                    {
                        ret = RES_ERROR;
                        goto exit;
                    }

                    __aeabi_memcpy(buff, cache, FF_MAX_SS);

                    count--;
                    sector++;
                    buff += FF_MAX_SS;
                }
            }
            else
            {
                while (count > 0)
                {
                    void *cache = cache_sector_get(pdrv, sector);

                    if (cache == NULL)
                    {
                        cache = cache_sector_add(pdrv, sector);

                        if (!io->readSectors(sector, 1, cache))
                        {
                            cache_sector_invalidate(pdrv, sector, sector);
                            ret = RES_ERROR;
                            goto exit;
                        }
                    }

                    __aeabi_memcpy(buff, cache, FF_MAX_SS);

                    count--;
                    sector++;
                    buff += FF_MAX_SS;
                }
            }

            ret = RES_OK;
            break;
        }

        default:
            ret = RES_PARERR;
            break;
    }

exit:
    comutex_release(&fs_io_mutex);

    return ret;
}

//-----------------------------------------------------------------------
// Write Sector(s)
//-----------------------------------------------------------------------

#if FF_FS_READONLY == 0

// pdrv:   Physical drive nmuber to identify the drive
// buff:   Data to be written
// sector: Start sector in LBA
// count:  Number of sectors to write
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
    if (pdrv > DEV_MAX)
        return RES_NOTRDY;

    if (fs_initialized[pdrv] == 0)
        return RES_NOTRDY;

    comutex_acquire(&fs_io_mutex);

    DRESULT ret;

    switch (pdrv)
    {
        case DEV_DLDI:
        case DEV_SD:
        case DEV_NAND:
        {
            cache_sector_invalidate(pdrv, sector, sector + count - 1);

            const DISC_INTERFACE *io = fs_io[pdrv];
            // The DSi SD driver supports unaligned buffers; we cannot make
            // the same guarantee for DLDI in practice.
#ifndef DISABLE_DIRECT_WRITES
            if (!memBufferIsInMainRam(buff, count << 9)
                || !(pdrv == DEV_SD || IS_WORD_ALIGNED(buff)))
#endif
            {
                // DLDI drivers expect a 4-byte aligned buffer.
                uint8_t *align_buffer = cache_sector_borrow();

                while (count > 0)
                {
                    __aeabi_memcpy(align_buffer, buff, FF_MAX_SS);
                    if (!io->writeSectors(sector, 1, align_buffer))
                    {
                        free(align_buffer);
                        ret = RES_ERROR;
                        goto exit;
                    }

                    count--;
                    sector++;
                    buff += FF_MAX_SS;
                }
            }
#ifndef DISABLE_DIRECT_WRITES
            else
            {
                if (!io->writeSectors(sector, count, buff))
                {
                    ret = RES_ERROR;
                    break;
                }
            }
#endif

            ret = RES_OK;
            break;
        }

        default:
            ret = RES_PARERR;
            break;
    }

exit:
    comutex_release(&fs_io_mutex);

    return ret;
}

#endif

//-----------------------------------------------------------------------
// Miscellaneous Functions
//-----------------------------------------------------------------------

// pdrv: Physical drive nmuber (0..)
// cmd:  Control code
// buff: Buffer to send/receive control data
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    (void)buff;

    if (pdrv > DEV_MAX)
        return RES_NOTRDY;

    if (!fs_initialized[pdrv])
        return RES_NOTRDY;

    // - CTRL_SYNC: Used for write flush operations.
    // - GET_SECTOR_COUNT: Used by f_mkfs and f_fdisk.
    // - GET_SECTOR_SIZE: Required only if FF_MAX_SS > FF_MIN_SS.
    // - GET_BLOCK_SIZE: Used by f_mkfs.
    // - CTRL_TRIM: Required when FF_USE_TRIM == 1.

    switch (pdrv)
    {
        case DEV_SD:
        case DEV_NAND:
            if (cmd == GET_SECTOR_COUNT)
            {
                *((LBA_t*) buff) = pdrv == DEV_SD ? sdmmc_GetSectors() : nand_GetSectors();
                return RES_OK;
            }

            // Fall through

        case DEV_DLDI:
            // This command flushes the writeback cache, but there is no such cache right now.
            if (cmd == CTRL_SYNC)
                return RES_OK;

            return RES_PARERR;

        default:
            return RES_PARERR;
    }
}

DWORD get_fattime(void)
{
    time_t t = time(0);
    struct tm *stm = localtime(&t);

    return fatfs_timestamp_to_fattime(stm);
}
