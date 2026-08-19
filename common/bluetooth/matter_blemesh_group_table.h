/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATTER_BLEMESH_GROUP_TABLE_H
#define MATTER_BLEMESH_GROUP_TABLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MESH_GROUPS_MAX         16
#define MESH_GROUP_MEMBERS_MAX  100

typedef struct {
    uint16_t grp_addr;
    uint16_t member_count;
    uint16_t members[MESH_GROUP_MEMBERS_MAX];
} MeshGroupInfo;

typedef struct {
    uint8_t  type;       /* 0x01=GROUP_ADDED 0x03=MEMBER_ADDED 0x04=MEMBER_REMOVED */
    uint16_t grp_addr;
    uint16_t member_addr; /* only for MEMBER_ADDED/REMOVED */
    uint16_t member_count; /* only for GROUP_ADDED */
    uint16_t members[MESH_GROUP_MEMBERS_MAX]; /* only for GROUP_ADDED */
} MeshGroupDiffEvent;

/* Replace the entire group table with the new snapshot.
 * Computes diff vs old table and calls diff_cb for each change.
 * diff_cb may be NULL to skip BB06 notifications.
 */
void matter_blemesh_group_sync(const MeshGroupInfo *groups, uint32_t count,
                               void (*diff_cb)(const MeshGroupDiffEvent *ev));

/* Retrieve current group table from NVS */
int  matter_blemesh_group_list_get(MeshGroupInfo *out, uint32_t *count, uint32_t max);

/* Remove a specific node from every group it belongs to.
 * Calls member_removed_cb(grp_addr, member_addr) for each eviction.
 */
void matter_blemesh_group_remove_member(uint16_t member_addr,
                                        void (*member_removed_cb)(uint16_t grp_addr,
                                                                   uint16_t member_addr));

#ifdef __cplusplus
}
#endif

#endif /* MATTER_BLEMESH_GROUP_TABLE_H */
