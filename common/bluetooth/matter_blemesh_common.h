/*
 *    This module is a confidential and proprietary property of RealTek and
 *    possession or use of this module requires written permission of RealTek.
 *
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *
 *    SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATTER_BLEMESH_COMMON_H
#define MATTER_BLEMESH_COMMON_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Re-init BLE as Mesh Device and start unprovisioned beacon.
 *
 * Disables the Matter commissioning BLE stack, then re-enables BLE with
 * Mesh Device profile. Call this after Matter commissioning is complete
 * (kCommissioningComplete event) or on boot when already commissioned.
 */
void matter_blemesh_post_commissioning_init(void);

#ifdef __cplusplus
}
#endif

#endif /* MATTER_BLEMESH_COMMON_H */
