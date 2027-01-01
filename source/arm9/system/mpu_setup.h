// SPDX-License-Identifier: Zlib
//
// Copyright (C) 2026 Antonio Niño Díaz

#ifndef ARM9_SYSTEM_MPU_SETUP_H__
#define ARM9_SYSTEM_MPU_SETUP_H__

#include <stdbool.h>

#include <nds/ndstypes.h>

void __libnds_mpu_setup(bool is_dsi_mode, bool is_debugger);

void __libnds_mpu_jump_past_dtcm(VoidFn address);
void libndsStacksSetup(void);

#endif // ARM9_SYSTEM_MPU_SETUP_H__
