/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATTER_BLEMESH_GATT_SERVICE_H
#define MATTER_BLEMESH_GATT_SERVICE_H

#include <stdint.h>
#include <matter_blemesh_node_table.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register BB01~BB07 GATT service.  Called once from matter_blemesh_post_commissioning_init(). */
void matter_blemesh_gatt_service_init(void);

/* Strong overrides for the weak stubs in matter_blemesh_common.c */
void matter_blemesh_gatt_notify_node_added(const MeshNodeInfo *node);
void matter_blemesh_gatt_notify_node_removed(uint16_t addr);

#ifdef __cplusplus
}
#endif

#endif /* MATTER_BLEMESH_GATT_SERVICE_H */
