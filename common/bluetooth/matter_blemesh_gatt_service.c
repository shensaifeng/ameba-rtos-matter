/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 *
 *  BLE GATT Service for BLE Mesh Bridge phone sync.
 *  Implements BB01~BB07 per SPEC-mesh-bridge-gatt.md.
 *
 *  Attribute index map (indices used in notify/write callbacks):
 *   0  Primary Service
 *   1  BB01 declaration      (WRITE_NO_RSP)
 *   2  BB01 value
 *   3  BB02 declaration      (NOTIFY)
 *   4  BB02 value
 *   5  BB02 CCCD
 *   6  BB03 declaration      (WRITE_NO_RSP)
 *   7  BB03 value
 *   8  BB04 declaration      (NOTIFY)
 *   9  BB04 value
 *  10  BB04 CCCD
 *  11  BB05 declaration      (NOTIFY)
 *  12  BB05 value
 *  13  BB05 CCCD
 *  14  BB06 declaration      (NOTIFY)
 *  15  BB06 value
 *  16  BB06 CCCD
 *  17  BB07 declaration      (WRITE_NO_RSP)
 *  18  BB07 value
 */

#include <platform_stdlib.h>
#include <stdbool.h>
#include <rtk_bt_gatts.h>
#include <rtk_bt_att_defs.h>
#include <rtk_bt_common.h>
#include <matter_blemesh_gatt_service.h>
#include <matter_blemesh_common.h>
#include <matter_blemesh_group_table.h>

#define GATT_LOG(...)  printf("[GATT_MESH] " __VA_ARGS__)

/* ========================================================================= */
/* UUIDs                                                                      */
/* ========================================================================= */
/* Service:  E57A3F9C-441B-4A8F-B26C-21D508F30001
 * Char BBxx: E57A3F9C-441B-4A8F-B26C-21D508F3BBxx
 * BT_UUID_DECLARE_128 expects bytes in little-endian order (LSB first).
 */
#define UUID128_SVC  0x01,0x00,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5
#define UUID128_BB01 0x01,0xBB,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5
#define UUID128_BB02 0x02,0xBB,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5
#define UUID128_BB03 0x03,0xBB,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5
#define UUID128_BB04 0x04,0xBB,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5
#define UUID128_BB05 0x05,0xBB,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5
#define UUID128_BB06 0x06,0xBB,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5
#define UUID128_BB07 0x07,0xBB,0xF3,0x08,0xD5,0x21,0x6C,0xB2,0x8F,0x4A,0x1B,0x44,0x9C,0x3F,0x7A,0xE5

/* ========================================================================= */
/* Attribute table (19 entries)                                               */
/* ========================================================================= */
#define MESH_BRIDGE_APP_ID   0x09   /* arbitrary ID, must not collide */

static rtk_bt_gatt_attr_t mesh_bridge_attrs[] = {
    /* 0 */ RTK_BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_128(UUID128_SVC)),

    /* 1,2 */ RTK_BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID128_BB01),
                RTK_BT_GATT_CHRC_WRITE_WITHOUT_RESP, RTK_BT_GATT_PERM_WRITE),
    /* 3,4,5 */ RTK_BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID128_BB02),
                RTK_BT_GATT_CHRC_NOTIFY, RTK_BT_GATT_PERM_NONE),
    RTK_BT_GATT_CCC(RTK_BT_GATT_PERM_READ | RTK_BT_GATT_PERM_WRITE),

    /* 6,7 */ RTK_BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID128_BB03),
                RTK_BT_GATT_CHRC_WRITE_WITHOUT_RESP, RTK_BT_GATT_PERM_WRITE),
    /* 8,9,10 */ RTK_BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID128_BB04),
                RTK_BT_GATT_CHRC_NOTIFY, RTK_BT_GATT_PERM_NONE),
    RTK_BT_GATT_CCC(RTK_BT_GATT_PERM_READ | RTK_BT_GATT_PERM_WRITE),

    /* 11,12,13 */ RTK_BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID128_BB05),
                RTK_BT_GATT_CHRC_NOTIFY, RTK_BT_GATT_PERM_NONE),
    RTK_BT_GATT_CCC(RTK_BT_GATT_PERM_READ | RTK_BT_GATT_PERM_WRITE),

    /* 14,15,16 */ RTK_BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID128_BB06),
                RTK_BT_GATT_CHRC_NOTIFY, RTK_BT_GATT_PERM_NONE),
    RTK_BT_GATT_CCC(RTK_BT_GATT_PERM_READ | RTK_BT_GATT_PERM_WRITE),

    /* 17,18 */ RTK_BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID128_BB07),
                RTK_BT_GATT_CHRC_WRITE_WITHOUT_RESP, RTK_BT_GATT_PERM_WRITE),
};

/* Attribute value indices (the "value" attr, not the declaration) */
#define IDX_BB01_VAL   2
#define IDX_BB02_VAL   4
#define IDX_BB03_VAL   7
#define IDX_BB04_VAL   9
#define IDX_BB05_VAL  12
#define IDX_BB06_VAL  15
#define IDX_BB07_VAL  18

/* ========================================================================= */
/* Connection tracking                                                        */
/* ========================================================================= */
static uint16_t s_conn_handle = 0xFFFF;

/* ========================================================================= */
/* BB01 state machine                                                         */
/* ========================================================================= */
#define BB01_NODES_MAX  100
#define BB01_IDLE    0
#define BB01_STARTED 1

typedef struct {
    uint8_t      state;
    uint16_t     expected;
    uint16_t     received;
    MeshNodeInfo nodes[BB01_NODES_MAX];
} BB01State;

static BB01State s_bb01;

/* ========================================================================= */
/* BB03 state machine                                                         */
/* ========================================================================= */
#define BB03_GROUPS_MAX  16

typedef struct {
    uint8_t       state;           /* 0=idle, 1=started */
    uint16_t      expected_groups;
    uint16_t      received_groups;
    /* current group being assembled */
    uint16_t      cur_grp_addr;
    uint16_t      cur_member_expected;
    uint16_t      cur_member_received;
    MeshGroupInfo groups[BB03_GROUPS_MAX];
} BB03State;

static BB03State s_bb03;

/* ========================================================================= */
/* Low-level notify helper                                                    */
/* ========================================================================= */
static void bb_notify(uint16_t idx, const uint8_t *data, uint16_t len)
{
    if (s_conn_handle == 0xFFFF) return;
    rtk_bt_gatts_ntf_and_ind_param_t ntf = {0};
    ntf.app_id      = MESH_BRIDGE_APP_ID;
    ntf.conn_handle = s_conn_handle;
    ntf.index       = idx;
    ntf.len         = len;
    ntf.data        = (void *)data;
    uint16_t ret = rtk_bt_gatts_notify(&ntf);
    if (ret) {
        GATT_LOG("notify idx=%u failed: 0x%x\r\n", idx, ret);
    }
}

/* ========================================================================= */
/* BB02 — result notification                                                 */
/* ========================================================================= */
#define BB02_SOURCE_BB01  0x01
#define BB02_SOURCE_BB07  0x07

#define BB_STATUS_OK          0x00
#define BB_STATUS_OVERFLOW    0x01
#define BB_STATUS_PROTO_ERR   0x02
#define BB_STATUS_NOT_FOUND   0x03
#define BB_STATUS_INVALID     0x04
#define BB_STATUS_INTERNAL    0x05
#define BB_STATUS_NOT_PROV    0x06

static void bb02_send_bb01_result(uint8_t status, uint16_t count)
{
    uint8_t buf[4] = { BB02_SOURCE_BB01, status,
                       (uint8_t)(count & 0xFF), (uint8_t)(count >> 8) };
    bb_notify(IDX_BB02_VAL, buf, sizeof(buf));
}

static void bb02_send_bb07_del_result(uint8_t status, uint16_t addr)
{
    uint8_t buf[5] = { BB02_SOURCE_BB07, status, 0x02,
                       (uint8_t)(addr & 0xFF), (uint8_t)(addr >> 8) };
    bb_notify(IDX_BB02_VAL, buf, sizeof(buf));
}

static void bb02_send_bb07_list_started(void)
{
    uint8_t buf[3] = { BB02_SOURCE_BB07, BB_STATUS_OK, 0x03 };
    bb_notify(IDX_BB02_VAL, buf, sizeof(buf));
}

/* ========================================================================= */
/* BB04 — group sync result                                                   */
/* ========================================================================= */
static void bb04_send(uint8_t status, uint16_t grp_count)
{
    uint8_t buf[3] = { status,
                       (uint8_t)(grp_count & 0xFF), (uint8_t)(grp_count >> 8) };
    bb_notify(IDX_BB04_VAL, buf, sizeof(buf));
}

/* ========================================================================= */
/* BB05 — node event notification                                             */
/* ========================================================================= */
#define BB05_NODE_ADDED   0x01
#define BB05_NODE_REMOVED 0x02
#define BB05_LIST_ITEM    0x03
#define BB05_LIST_DONE    0xFF

static void bb05_send_node(uint8_t event_type, const MeshNodeInfo *node)
{
    uint16_t ep = matter_blemesh_get_endpoint_id(node->addr);
    uint8_t  active = (ep != 0xFFFF) ? 1 : 0;
    uint8_t  name_len = (uint8_t)strlen(node->name);
    if (name_len > 31) name_len = 31;

    uint8_t buf[1 + 2 + 1 + 1 + 31 + 2 + 1];
    uint8_t *p = buf;
    *p++ = event_type;
    *p++ = (uint8_t)(node->addr & 0xFF);
    *p++ = (uint8_t)(node->addr >> 8);
    *p++ = node->device_type;
    *p++ = name_len;
    memcpy(p, node->name, name_len); p += name_len;
    *p++ = (uint8_t)(ep & 0xFF);
    *p++ = (uint8_t)(ep >> 8);
    *p++ = active;

    bb_notify(IDX_BB05_VAL, buf, (uint16_t)(p - buf));
}

static void bb05_send_removed(uint16_t addr)
{
    uint8_t buf[3] = { BB05_NODE_REMOVED,
                       (uint8_t)(addr & 0xFF), (uint8_t)(addr >> 8) };
    bb_notify(IDX_BB05_VAL, buf, sizeof(buf));
}

static void bb05_send_list_done(void)
{
    uint8_t b = BB05_LIST_DONE;
    bb_notify(IDX_BB05_VAL, &b, 1);
}

/* ========================================================================= */
/* BB06 — group event notification                                            */
/* ========================================================================= */
#define BB06_GROUP_ADDED    0x01
/* 0x02 GROUP_REMOVED not implemented */
#define BB06_MEMBER_ADDED   0x03
#define BB06_MEMBER_REMOVED 0x04
#define BB06_FULL_DUMP_DONE 0xFF

static void bb06_send_group_added(uint16_t grp_addr,
                                  const uint16_t *members, uint16_t cnt)
{
    /* [0x01][grp_lo][grp_hi][cnt_lo][cnt_hi][m0_lo][m0_hi]... */
    uint8_t buf[5 + MESH_GROUP_MEMBERS_MAX * 2];
    uint8_t *p = buf;
    *p++ = BB06_GROUP_ADDED;
    *p++ = (uint8_t)(grp_addr & 0xFF); *p++ = (uint8_t)(grp_addr >> 8);
    *p++ = (uint8_t)(cnt & 0xFF);      *p++ = (uint8_t)(cnt >> 8);
    for (uint16_t i = 0; i < cnt; i++) {
        *p++ = (uint8_t)(members[i] & 0xFF);
        *p++ = (uint8_t)(members[i] >> 8);
    }
    bb_notify(IDX_BB06_VAL, buf, (uint16_t)(p - buf));
}

static void bb06_send_member_event(uint8_t type, uint16_t grp_addr, uint16_t member_addr)
{
    uint8_t buf[5] = { type,
                       (uint8_t)(grp_addr & 0xFF),   (uint8_t)(grp_addr >> 8),
                       (uint8_t)(member_addr & 0xFF), (uint8_t)(member_addr >> 8) };
    bb_notify(IDX_BB06_VAL, buf, sizeof(buf));
}

static void bb06_send_full_dump_done(void)
{
    uint8_t b = BB06_FULL_DUMP_DONE;
    bb_notify(IDX_BB06_VAL, &b, 1);
}

/* Callback used by matter_blemesh_group_sync() */
static void on_group_diff(const MeshGroupDiffEvent *ev)
{
    switch (ev->type) {
    case 0x01: /* GROUP_ADDED */
        bb06_send_group_added(ev->grp_addr, ev->members, ev->member_count);
        break;
    case 0x03: /* MEMBER_ADDED */
        bb06_send_member_event(BB06_MEMBER_ADDED, ev->grp_addr, ev->member_addr);
        break;
    case 0x04: /* MEMBER_REMOVED */
        bb06_send_member_event(BB06_MEMBER_REMOVED, ev->grp_addr, ev->member_addr);
        break;
    default:
        break;
    }
}

/* Callback used by matter_blemesh_group_remove_member() */
static void on_member_removed_from_group(uint16_t grp_addr, uint16_t member_addr)
{
    bb06_send_member_event(BB06_MEMBER_REMOVED, grp_addr, member_addr);
}

/* ========================================================================= */
/* BB01 processing (called at END)                                            */
/* ========================================================================= */
static void bb01_process_end(void)
{
    uint16_t ok = 0;
    for (uint16_t i = 0; i < s_bb01.received; i++) {
        matter_blemesh_node_add_persistent(&s_bb01.nodes[i]);
        ok++;
    }
    bb02_send_bb01_result(BB_STATUS_OK, ok);
    memset(&s_bb01, 0, sizeof(s_bb01));
}

static void bb01_handle_write(const uint8_t *data, uint16_t len)
{
    if (len < 1) return;
    uint8_t cmd = data[0];

    if (cmd == 0x01) { /* START */
        memset(&s_bb01, 0, sizeof(s_bb01));
        if (len >= 3) {
            s_bb01.expected = (uint16_t)(data[1] | (data[2] << 8));
        }
        s_bb01.state = BB01_STARTED;
        GATT_LOG("BB01 START, expected=%u\r\n", s_bb01.expected);
    } else if (cmd == 0x02) { /* DATA */
        if (s_bb01.state != BB01_STARTED) {
            bb02_send_bb01_result(BB_STATUS_PROTO_ERR, 0);
            return;
        }
        /* Parse variable-length NODE_ENTRY records */
        uint16_t off = 1;
        while (off + 4 <= len) {
            if (s_bb01.received >= BB01_NODES_MAX) {
                bb02_send_bb01_result(BB_STATUS_OVERFLOW, s_bb01.received);
                return;
            }
            MeshNodeInfo *ni = &s_bb01.nodes[s_bb01.received];
            ni->addr        = (uint16_t)(data[off] | (data[off+1] << 8));
            ni->device_type = data[off+2];
            uint8_t nl      = data[off+3];
            if (nl > 31) nl = 31;
            off += 4;
            if (nl > 0) {
                if (off + nl > len) break; /* truncated, skip */
                memcpy(ni->name, &data[off], nl);
                ni->name[nl] = '\0';
                off += nl;
            } else {
                /* auto-generate name */
                snprintf(ni->name, sizeof(ni->name), "MeshNode_0x%04X", ni->addr);
            }
            s_bb01.received++;
        }
    } else if (cmd == 0x03) { /* END */
        if (s_bb01.state != BB01_STARTED) {
            bb02_send_bb01_result(BB_STATUS_PROTO_ERR, 0);
            return;
        }
        bb01_process_end();
    }
}

/* ========================================================================= */
/* BB03 processing                                                            */
/* ========================================================================= */
static void bb03_commit_current_group(void)
{
    if (s_bb03.received_groups >= BB03_GROUPS_MAX) return;
    s_bb03.groups[s_bb03.received_groups] = (MeshGroupInfo){
        .grp_addr     = s_bb03.cur_grp_addr,
        .member_count = s_bb03.cur_member_received,
    };
    /* members already written into s_bb03.groups[received_groups].members */
    s_bb03.received_groups++;
}

static void bb03_handle_write(const uint8_t *data, uint16_t len)
{
    if (len < 1) return;
    uint8_t cmd = data[0];

    if (cmd == 0x01) { /* BEGIN */
        memset(&s_bb03, 0, sizeof(s_bb03));
        if (len >= 3) {
            s_bb03.expected_groups = (uint16_t)(data[1] | (data[2] << 8));
        }
        s_bb03.state = 1;
        GATT_LOG("BB03 BEGIN, groups=%u\r\n", s_bb03.expected_groups);
    } else if (cmd == 0x02) { /* HEADER */
        if (s_bb03.state != 1) {
            bb04_send(BB_STATUS_PROTO_ERR, 0); return;
        }
        if (s_bb03.cur_member_received > 0) {
            bb03_commit_current_group();
        }
        if (len >= 5) {
            s_bb03.cur_grp_addr        = (uint16_t)(data[1] | (data[2] << 8));
            s_bb03.cur_member_expected = (uint16_t)(data[3] | (data[4] << 8));
        }
        s_bb03.cur_member_received = 0;
        if (s_bb03.received_groups < BB03_GROUPS_MAX) {
            s_bb03.groups[s_bb03.received_groups].grp_addr = s_bb03.cur_grp_addr;
            s_bb03.groups[s_bb03.received_groups].member_count = 0;
        }
        GATT_LOG("BB03 HEADER grp=0x%04x members=%u\r\n",
                 s_bb03.cur_grp_addr, s_bb03.cur_member_expected);
    } else if (cmd == 0x03) { /* DATA */
        if (s_bb03.state != 1) {
            bb04_send(BB_STATUS_PROTO_ERR, 0); return;
        }
        uint16_t off = 1;
        while (off + 2 <= len && s_bb03.received_groups < BB03_GROUPS_MAX) {
            MeshGroupInfo *g = &s_bb03.groups[s_bb03.received_groups];
            if (g->member_count < MESH_GROUP_MEMBERS_MAX) {
                g->members[g->member_count++] =
                    (uint16_t)(data[off] | (data[off+1] << 8));
                s_bb03.cur_member_received++;
            }
            off += 2;
        }
    } else if (cmd == 0x04) { /* DONE */
        if (s_bb03.state != 1) {
            bb04_send(BB_STATUS_PROTO_ERR, 0); return;
        }
        if (s_bb03.cur_member_received > 0 || s_bb03.cur_grp_addr != 0) {
            bb03_commit_current_group();
        }
        matter_blemesh_group_sync(s_bb03.groups, s_bb03.received_groups, on_group_diff);
        bb04_send(BB_STATUS_OK, s_bb03.received_groups);
        GATT_LOG("BB03 DONE, synced %u groups\r\n", s_bb03.received_groups);
        memset(&s_bb03, 0, sizeof(s_bb03));
    }
}

/* ========================================================================= */
/* BB07 command dispatch                                                      */
/* ========================================================================= */
/* Static to avoid large stack allocations; BB07 commands are sequential */
static MeshNodeInfo  s_cmd_nodes[BB01_NODES_MAX];
static MeshGroupInfo s_cmd_groups[MESH_GROUPS_MAX];

static void bb07_cmd_full_dump(void)
{
    uint32_t ncount = 0;
    matter_blemesh_node_list_get(s_cmd_nodes, &ncount, BB01_NODES_MAX);
    for (uint32_t i = 0; i < ncount; i++) {
        bb05_send_node(BB05_LIST_ITEM, &s_cmd_nodes[i]);
    }
    bb05_send_list_done();

    uint32_t gcount = 0;
    matter_blemesh_group_list_get(s_cmd_groups, &gcount, MESH_GROUPS_MAX);
    for (uint32_t i = 0; i < gcount; i++) {
        bb06_send_group_added(s_cmd_groups[i].grp_addr,
                              s_cmd_groups[i].members,
                              s_cmd_groups[i].member_count);
    }
    bb06_send_full_dump_done();
}

static void bb07_cmd_del_node(uint16_t addr)
{
    uint32_t ncount = 0;
    matter_blemesh_node_list_get(s_cmd_nodes, &ncount, BB01_NODES_MAX);
    uint8_t found = 0;
    for (uint32_t i = 0; i < ncount; i++) {
        if (s_cmd_nodes[i].addr == addr) { found = 1; break; }
    }
    if (!found) {
        bb02_send_bb07_del_result(BB_STATUS_NOT_FOUND, addr);
        return;
    }
    matter_blemesh_group_remove_member(addr, on_member_removed_from_group);
    matter_blemesh_node_remove_persistent(addr);
    bb02_send_bb07_del_result(BB_STATUS_OK, addr);
}

static void bb07_cmd_list_nodes(void)
{
    bb02_send_bb07_list_started();

    uint32_t ncount = 0;
    matter_blemesh_node_list_get(s_cmd_nodes, &ncount, BB01_NODES_MAX);
    for (uint32_t i = 0; i < ncount; i++) {
        bb05_send_node(BB05_LIST_ITEM, &s_cmd_nodes[i]);
    }
    bb05_send_list_done();
}

static void bb07_handle_write(const uint8_t *data, uint16_t len)
{
    if (len < 1) return;
    switch (data[0]) {
    case 0x01:
        bb07_cmd_full_dump();
        break;
    case 0x02:
        if (len >= 3) {
            uint16_t addr = (uint16_t)(data[1] | (data[2] << 8));
            bb07_cmd_del_node(addr);
        }
        break;
    case 0x03:
        bb07_cmd_list_nodes();
        break;
    default:
        GATT_LOG("BB07 unknown cmd 0x%02x\r\n", data[0]);
        break;
    }
}

/* ========================================================================= */
/* GATT event callback                                                        */
/* ========================================================================= */
static rtk_bt_evt_cb_ret_t mesh_bridge_gatts_callback(uint8_t evt_code,
                                                       void *param, uint32_t len)
{
    (void)len;

    switch (evt_code) {
    case RTK_BT_GATTS_EVT_REGISTER_SERVICE: {
        rtk_bt_gatts_reg_ind_t *reg = (rtk_bt_gatts_reg_ind_t *)param;
        if (reg->app_id == MESH_BRIDGE_APP_ID) {
            GATT_LOG("Service registered, app_id=%u, status=%u\r\n",
                     reg->app_id, reg->reg_status);
        }
        break;
    }

    case RTK_BT_GATTS_EVT_CCCD_IND: {
        rtk_bt_gatts_cccd_ind_t *cccd = (rtk_bt_gatts_cccd_ind_t *)param;
        if (cccd->app_id != MESH_BRIDGE_APP_ID) break;
        /* Track the connection so we can notify later */
        s_conn_handle = cccd->conn_handle;
        GATT_LOG("CCCD idx=%u value=0x%04x conn=%u\r\n",
                 cccd->index, cccd->value, s_conn_handle);
        break;
    }

    case RTK_BT_GATTS_EVT_WRITE_IND: {
        rtk_bt_gatts_write_ind_t *wr = (rtk_bt_gatts_write_ind_t *)param;
        if (wr->app_id != MESH_BRIDGE_APP_ID) break;
        s_conn_handle = wr->conn_handle;
        /* WRITE_NO_RSP needs no response; only WRITE_REQ does */
        if (wr->type == RTK_BT_GATTS_WRITE_REQ) {
            rtk_bt_gatts_write_resp_param_t resp = {
                .app_id      = wr->app_id,
                .conn_handle = wr->conn_handle,
                .cid         = wr->cid,
                .index       = wr->index,
                .type        = (uint8_t)wr->type,
                .err_code    = 0,
            };
            rtk_bt_gatts_write_resp(&resp);
        }
        if (wr->index == IDX_BB01_VAL) {
            bb01_handle_write(wr->value, wr->len);
        } else if (wr->index == IDX_BB03_VAL) {
            bb03_handle_write(wr->value, wr->len);
        } else if (wr->index == IDX_BB07_VAL) {
            bb07_handle_write(wr->value, wr->len);
        }
        break;
    }

    case RTK_BT_GATTS_EVT_MTU_EXCHANGE: {
        rtk_bt_gatt_mtu_exchange_ind_t *mtu =
            (rtk_bt_gatt_mtu_exchange_ind_t *)param;
        GATT_LOG("MTU=%u conn=%u\r\n", mtu->mtu_size, mtu->conn_handle);
        s_conn_handle = mtu->conn_handle;
        break;
    }

    default:
        break;
    }
    return RTK_BT_EVT_CB_OK;
}

/* ========================================================================= */
/* Public API                                                                 */
/* ========================================================================= */
void matter_blemesh_gatt_service_init(void)
{
    static struct rtk_bt_gatt_service mesh_bridge_svc = RTK_BT_GATT_SERVICE(
        mesh_bridge_attrs, MESH_BRIDGE_APP_ID);
    mesh_bridge_svc.type = GATT_SERVICE_OVER_BLE;

    rtk_bt_evt_register_callback(RTK_BT_LE_GP_GATTS, mesh_bridge_gatts_callback);
    uint16_t ret = rtk_bt_gatts_register_service(&mesh_bridge_svc);
    if (ret) {
        GATT_LOG("Service registration failed: 0x%x\r\n", ret);
    } else {
        GATT_LOG("Service registered OK\r\n");
    }
}

/* Strong override for the weak stubs in matter_blemesh_common.c */
void matter_blemesh_gatt_notify_node_added(const MeshNodeInfo *node)
{
    bb05_send_node(BB05_NODE_ADDED, node);
}

void matter_blemesh_gatt_notify_node_removed(uint16_t addr)
{
    bb05_send_removed(addr);
}
