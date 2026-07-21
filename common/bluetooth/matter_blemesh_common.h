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

/**
 * @brief Send a Generic OnOff Set (unacknowledged) to a Mesh node or group.
 * @param dst_addr  Destination address: unicast (0x0001-0x7FFF) or group (0xC000-0xFEFF).
 * @param on_off    1 = ON, 0 = OFF.
 */
void matter_blemesh_onoff_set(uint16_t dst_addr, uint8_t on_off);

/**
 * @brief Report a Mesh node state change up to the Matter bridged endpoint.
 *
 * Called from BT task context (Client model callback).  Crosses into the
 * Matter event loop via ScheduleWork, looks up the unicast address in the
 * mapping table, and calls dev->Set() to update the bridged device's
 * attribute and trigger reporting to the Matter controller.
 *
 * @param src_addr  Source unicast address from the STATUS message.
 * @param on_off    1 = ON, 0 = OFF.
 */
void matter_blemesh_downlink_report(uint16_t src_addr, uint8_t on_off);

#ifdef __cplusplus
}
#endif

#endif /* MATTER_BLEMESH_COMMON_H */
