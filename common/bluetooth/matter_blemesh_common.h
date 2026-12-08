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
#include <matter_blemesh_node_table.h>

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

void matter_blemesh_node_add_persistent(const MeshNodeInfo *node);
void matter_blemesh_node_remove_persistent(uint16_t addr);
int  matter_blemesh_node_list_get(MeshNodeInfo *out, uint32_t *count, uint32_t max);

/**
 * @brief Remove every persisted mesh node/group from NVS and queue a remove
 *        event for each node, so the CCB task tears down all dynamic
 *        endpoints.  Lets the bridge be re-provisioned with a fresh (empty)
 *        ledger without touching Matter fabric / factory resetting.
 *
 * NVS is cleared synchronously; the endpoint teardown happens asynchronously
 * via the node-event queue (call LIST a little later to confirm).
 */
void matter_blemesh_nodes_clear_persistent(void);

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
