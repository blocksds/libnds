// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2024 Adrian "asie" Siekierka

#ifndef SYS_DIRENT_H__
#define SYS_DIRENT_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <sys/types.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#include_next <sys/dirent.h>
#pragma GCC diagnostic pop

#define MAXNAMLEN NAME_MAX

struct libnds_dirent {
    // POSIX compliant directory entry.
    struct dirent dirent;

    // libnds's extended fields
    off_t file_size;
    uint8_t fat_attributes;
};

struct __dirstream
{
    // Buffer containing the returned directory entry.
    struct libnds_dirent libnds_dirent;

    // Pointer to native directory structure.
    void *dp;

    // Index within the directory.
    off_t index;

    // Type of native directory structure pointer.
    uint8_t dptype;
};

#ifdef __cplusplus
}
#endif

#endif // SYS_DIRENT_H__
