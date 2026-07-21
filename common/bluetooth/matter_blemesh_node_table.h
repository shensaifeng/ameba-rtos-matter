/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATTER_BLEMESH_NODE_TABLE_H
#define MATTER_BLEMESH_NODE_TABLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MESH_DEVICE_TYPE_ONOFF = 0,
} MeshDeviceType;

typedef struct {
    uint16_t addr;       /* unicast (0x0001-0x7FFF) or group (0xC000-0xFEFF) */
    uint8_t  device_type; /* MeshDeviceType */
    char     name[32];
} MeshNodeInfo;

typedef enum {
    MESH_NODE_EVT_INJECT = 0,
    MESH_NODE_EVT_REMOVE,
} MeshNodeEvtType;

typedef struct {
    MeshNodeEvtType type;
    MeshNodeInfo    node; /* for REMOVE, only addr is used */
} MeshNodeEvent;

/* Must be called once before inject/remove/receive */
void matter_blemesh_node_table_init(void);

/* Queue an inject event; safe to call from any task/ISR */
void matter_blemesh_node_inject(const MeshNodeInfo *node);

/* Queue a remove event */
void matter_blemesh_node_remove(uint16_t addr);

/* Block until an event arrives or timeout_ms elapses.
 * Returns 0 on success, -1 on timeout/error.
 * Pass 0xFFFFFFFF to block forever. */
int  matter_blemesh_node_receive(MeshNodeEvent *out_event, uint32_t timeout_ms);

/* Persist node to NVS and queue an inject event.
 * No-op if addr already stored. */
void matter_blemesh_node_add_persistent(const MeshNodeInfo *node);

/* Remove node from NVS and queue a remove event. */
void matter_blemesh_node_remove_persistent(uint16_t addr);

/* Print all nodes currently stored in NVS with their active endpoint IDs. */
void matter_blemesh_node_list_nvs(void);

/* Query runtime endpoint ID for an addr. Returns 0xFFFF if not active. */
uint16_t matter_blemesh_get_endpoint_id(uint16_t addr);

#ifdef __cplusplus
}
#endif

#endif /* MATTER_BLEMESH_NODE_TABLE_H */
