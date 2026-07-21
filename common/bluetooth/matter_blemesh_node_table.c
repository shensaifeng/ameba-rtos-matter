/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 */

#include <platform_stdlib.h>
#include <osif.h>
#include <matter_blemesh_node_table.h>

#define NODETBL_LOG(...)     printf("[MESHTBL] " __VA_ARGS__)
#define NODE_EVENT_QUEUE_DEPTH  16

static void *s_queue = NULL;

void matter_blemesh_node_table_init(void)
{
    if (s_queue) {
        return;
    }
    osif_msg_queue_create(&s_queue, NODE_EVENT_QUEUE_DEPTH, sizeof(MeshNodeEvent));
    NODETBL_LOG("queue ready (depth=%d)\r\n", NODE_EVENT_QUEUE_DEPTH);
}

void matter_blemesh_node_inject(const MeshNodeInfo *node)
{
    if (!s_queue || !node) {
        return;
    }
    MeshNodeEvent evt;
    evt.type = MESH_NODE_EVT_INJECT;
    evt.node = *node;
    if (!osif_msg_send(s_queue, &evt, 0)) {
        NODETBL_LOG("queue full, drop inject 0x%04x\r\n", node->addr);
    } else {
        NODETBL_LOG("queued inject 0x%04x [%s]\r\n", node->addr, node->name);
    }
}

void matter_blemesh_node_remove(uint16_t addr)
{
    if (!s_queue) {
        return;
    }
    MeshNodeEvent evt;
    evt.type      = MESH_NODE_EVT_REMOVE;
    evt.node.addr = addr;
    if (!osif_msg_send(s_queue, &evt, 0)) {
        NODETBL_LOG("queue full, drop remove 0x%04x\r\n", addr);
    } else {
        NODETBL_LOG("queued remove 0x%04x\r\n", addr);
    }
}

int matter_blemesh_node_receive(MeshNodeEvent *out_event, uint32_t timeout_ms)
{
    if (!s_queue || !out_event) {
        return -1;
    }
    return osif_msg_recv(s_queue, out_event, timeout_ms) ? 0 : -1;
}
