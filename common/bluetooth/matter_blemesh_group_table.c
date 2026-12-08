/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 */

#include <platform_stdlib.h>
#include <matter_blemesh_group_table.h>
#include <kv.h>
#include <osif.h>

#define GROUPS_NVS_KEY  "mesh_groups"

/* NVS wire format (little-endian):
 *   uint32_t  count
 *   per group:
 *     uint16_t  grp_addr
 *     uint16_t  member_count
 *     uint16_t  members[member_count]
 */
#define GRP_NVS_BUF_SIZE \
    (sizeof(uint32_t) + \
     MESH_GROUPS_MAX * (sizeof(uint16_t) * 2 + MESH_GROUP_MEMBERS_MAX * sizeof(uint16_t)))

static uint8_t       s_grp_nvs_buf[GRP_NVS_BUF_SIZE];
static MeshGroupInfo s_rm_table[MESH_GROUPS_MAX];  /* scratch for group_remove_member/group_remove */
static void         *s_grp_mutex = NULL;

static void grp_mutex_init(void)
{
    if (!s_grp_mutex) {
        osif_mutex_create(&s_grp_mutex);
    }
}

/* Deserialize NVS buf → MeshGroupInfo[].  Caller holds mutex. */
static int grp_nvs_read(MeshGroupInfo *out, uint32_t *count)
{
    int32_t sz = rt_kv_size(GROUPS_NVS_KEY);
    if (sz < (int32_t)sizeof(uint32_t)) {
        *count = 0;
        return -1;
    }
    if (sz > (int32_t)sizeof(s_grp_nvs_buf)) sz = (int32_t)sizeof(s_grp_nvs_buf);
    rt_kv_get(GROUPS_NVS_KEY, s_grp_nvs_buf, sz);

    uint32_t n;
    memcpy(&n, s_grp_nvs_buf, sizeof(uint32_t));
    if (n > MESH_GROUPS_MAX) n = MESH_GROUPS_MAX;

    uint32_t off = sizeof(uint32_t);
    for (uint32_t i = 0; i < n; i++) {
        if (off + 4 > (uint32_t)sz) { n = i; break; }
        uint16_t ga, mc;
        memcpy(&ga, s_grp_nvs_buf + off, 2); off += 2;
        memcpy(&mc, s_grp_nvs_buf + off, 2); off += 2;
        if (mc > MESH_GROUP_MEMBERS_MAX) mc = MESH_GROUP_MEMBERS_MAX;
        out[i].grp_addr     = ga;
        out[i].member_count = mc;
        uint32_t bytes = mc * sizeof(uint16_t);
        if (off + bytes > (uint32_t)sz) bytes = (uint32_t)sz - off;
        if (bytes > 0) memcpy(out[i].members, s_grp_nvs_buf + off, bytes);
        off += mc * sizeof(uint16_t);
    }
    *count = n;
    return 0;
}

/* Serialize MeshGroupInfo[] → NVS.  Caller holds mutex. */
static void grp_nvs_write(const MeshGroupInfo *groups, uint32_t count)
{
    uint32_t off = 0;
    memcpy(s_grp_nvs_buf + off, &count, sizeof(uint32_t)); off += sizeof(uint32_t);
    for (uint32_t i = 0; i < count; i++) {
        uint16_t mc = groups[i].member_count;
        if (mc > MESH_GROUP_MEMBERS_MAX) mc = MESH_GROUP_MEMBERS_MAX;
        memcpy(s_grp_nvs_buf + off, &groups[i].grp_addr, 2); off += 2;
        memcpy(s_grp_nvs_buf + off, &mc,                 2); off += 2;
        memcpy(s_grp_nvs_buf + off, groups[i].members, mc * sizeof(uint16_t));
        off += mc * sizeof(uint16_t);
    }
    rt_kv_set(GROUPS_NVS_KEY, s_grp_nvs_buf, (int32_t)off);
}

void matter_blemesh_group_sync(const MeshGroupInfo *groups, uint32_t count)
{
    grp_mutex_init();
    osif_mutex_take(s_grp_mutex, 0xFFFFFFFF);

    if (count > MESH_GROUPS_MAX) count = MESH_GROUPS_MAX;
    grp_nvs_write(groups, count);

    osif_mutex_give(s_grp_mutex);
}

int matter_blemesh_group_list_get(MeshGroupInfo *out, uint32_t *count, uint32_t max)
{
    grp_mutex_init();
    osif_mutex_take(s_grp_mutex, 0xFFFFFFFF);
    uint32_t n = 0;
    int rc = grp_nvs_read(out, &n);
    if (n > max) n = max;
    *count = n;
    osif_mutex_give(s_grp_mutex);
    return rc;
}

void matter_blemesh_group_remove_member(uint16_t member_addr)
{
    grp_mutex_init();
    osif_mutex_take(s_grp_mutex, 0xFFFFFFFF);

    uint32_t count = 0;
    if (grp_nvs_read(s_rm_table, &count) != 0 || count == 0) {
        osif_mutex_give(s_grp_mutex);
        return;
    }

    uint8_t dirty = 0;
    for (uint32_t i = 0; i < count; i++) {
        MeshGroupInfo *g = &s_rm_table[i];
        for (uint16_t m = 0; m < g->member_count; m++) {
            if (g->members[m] == member_addr) {
                g->members[m] = g->members[--g->member_count];
                dirty = 1;
                /* re-check swapped element at same index */
                if (m < g->member_count) m--;
            }
        }
    }
    if (dirty) {
        grp_nvs_write(s_rm_table, count);
    }
    osif_mutex_give(s_grp_mutex);
}

void matter_blemesh_group_remove(uint16_t grp_addr)
{
    grp_mutex_init();
    osif_mutex_take(s_grp_mutex, 0xFFFFFFFF);

    uint32_t count = 0;
    if (grp_nvs_read(s_rm_table, &count) != 0 || count == 0) {
        osif_mutex_give(s_grp_mutex);
        return;
    }

    uint32_t idx = count;
    for (uint32_t i = 0; i < count; i++) {
        if (s_rm_table[i].grp_addr == grp_addr) {
            idx = i;
            break;
        }
    }
    if (idx == count) {
        osif_mutex_give(s_grp_mutex);
        return;
    }

    s_rm_table[idx] = s_rm_table[--count];
    grp_nvs_write(s_rm_table, count);

    osif_mutex_give(s_grp_mutex);
}
