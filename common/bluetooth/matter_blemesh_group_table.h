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

/* Replace the entire group table with the new snapshot (full overwrite, not a merge). */
void matter_blemesh_group_sync(const MeshGroupInfo *groups, uint32_t count);

/* Retrieve current group table from NVS */
int  matter_blemesh_group_list_get(MeshGroupInfo *out, uint32_t *count, uint32_t max);

/* Remove a specific node from every group it belongs to. */
void matter_blemesh_group_remove_member(uint16_t member_addr);

/* Remove a group entity entirely, identified by its own grp_addr (not as a member
 * of another group).
 */
void matter_blemesh_group_remove(uint16_t grp_addr);

#ifdef __cplusplus
}
#endif

#endif /* MATTER_BLEMESH_GROUP_TABLE_H */
