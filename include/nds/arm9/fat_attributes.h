// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

/// @file nds/arm9/fat_attributes.h
///
/// @brief Defines for FAT filesystem attributes to be used by the various apis.

#ifndef LIBNDS_NDS_FAT_ATTRIBUTES_H__
#define LIBNDS_NDS_FAT_ATTRIBUTES_H__

#ifdef __cplusplus
extern "C" {
#endif

// FAT file attributes
#define ATTR_ARCHIVE    0x20 ///< Archive
#define ATTR_DIRECTORY  0x10 ///< Directory
#define ATTR_VOLUME     0x08 ///< Volume (Unused in FatFs)
#define ATTR_SYSTEM     0x04 ///< System
#define ATTR_HIDDEN     0x02 ///< Hidden
#define ATTR_READONLY   0x01 ///< Read only

#ifdef __cplusplus
}
#endif

#endif // LIBNDS_NDS_FAT_ATTRIBUTES_H__
