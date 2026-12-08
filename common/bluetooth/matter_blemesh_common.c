/*
 *    This module is a confidential and proprietary property of RealTek and
 *    possession or use of this module requires written permission of RealTek.
 *
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *
 *    SPDX-License-Identifier: Apache-2.0
 */

#include <platform_stdlib.h>
#include <platform_autoconf.h>

#if defined(CONFIG_BT_MESH_DEVICE_MATTER) && CONFIG_BT_MESH_DEVICE_MATTER

#include <rtk_bt_common.h>
#include <rtk_bt_mesh_common.h>
#include <rtk_bt_mesh_generic_onoff_model.h>
#include <bt_utils.h>

#include <matter_blemesh_common.h>
#include <matter_blemesh_node_table.h>
#include <matter_blemesh_group_table.h>
#include <matter_blemesh_gatt_service.h>
#include <matter_blemgr_common.h>
#include <kv.h>
#include <osif.h>

extern int ble_mesh_device_enable(void);

/*============================================================================*
 *                              Logging
 *============================================================================*/
#define BLEMESH_LOG(...)  printf("[BLEMESH] " __VA_ARGS__)

static volatile bool mesh_stack_ready = false;
static volatile bool mesh_provisioned = false;
static volatile bool nvs_injected     = false;

/*============================================================================*
 *                              NVS Node Persistence
 *============================================================================*/
#define MESH_NODES_NVS_KEY  "mesh_nodes"
#define MESH_NODES_MAX      100

#define NVS_NODE_BUF_SIZE   (sizeof(uint32_t) + MESH_NODES_MAX * sizeof(MeshNodeInfo))
static uint8_t   s_nvs_node_buf[NVS_NODE_BUF_SIZE];
static MeshNodeInfo s_nodes_work_buf[MESH_NODES_MAX];
static void     *s_nvs_mutex = NULL;

static void nvs_mutex_init(void)
{
    if (!s_nvs_mutex) {
        osif_mutex_create(&s_nvs_mutex);
    }
}

static int nvs_read_nodes(MeshNodeInfo *nodes, uint32_t *count)
{
    int32_t sz = rt_kv_size(MESH_NODES_NVS_KEY);
    if (sz < (int32_t)sizeof(uint32_t)) {
        *count = 0;
        return -1;
    }
    if (sz > (int32_t)sizeof(s_nvs_node_buf)) {
        sz = (int32_t)sizeof(s_nvs_node_buf);
    }
    rt_kv_get(MESH_NODES_NVS_KEY, s_nvs_node_buf, sz);
    memcpy(count, s_nvs_node_buf, sizeof(uint32_t));
    if (*count > MESH_NODES_MAX) {
        *count = MESH_NODES_MAX;
    }
    memcpy(nodes, s_nvs_node_buf + sizeof(uint32_t), *count * sizeof(MeshNodeInfo));
    return 0;
}

static int nvs_write_nodes(const MeshNodeInfo *nodes, uint32_t count)
{
    memcpy(s_nvs_node_buf, &count, sizeof(uint32_t));
    memcpy(s_nvs_node_buf + sizeof(uint32_t), nodes, count * sizeof(MeshNodeInfo));
    return rt_kv_set(MESH_NODES_NVS_KEY, s_nvs_node_buf,
                     (int32_t)(sizeof(uint32_t) + count * sizeof(MeshNodeInfo)));
}

static void matter_blemesh_load_nodes_from_nvs(void)
{
    if (nvs_injected) {
        return;
    }
    nvs_injected = true;

    nvs_mutex_init();
    osif_mutex_take(s_nvs_mutex, 0xFFFFFFFF);
    uint32_t count = 0;
    if (nvs_read_nodes(s_nodes_work_buf, &count) != 0 || count == 0) {
        BLEMESH_LOG("No mesh nodes in NVS\r\n");
        osif_mutex_give(s_nvs_mutex);
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        BLEMESH_LOG("Loading NVS node[%u]: addr=0x%04x name=%s\r\n",
                    i, s_nodes_work_buf[i].addr, s_nodes_work_buf[i].name);
        matter_blemesh_node_inject(&s_nodes_work_buf[i]);
    }
    BLEMESH_LOG("Loaded %u node(s) from NVS\r\n", (unsigned)count);
    osif_mutex_give(s_nvs_mutex);
}

void matter_blemesh_node_add_persistent(const MeshNodeInfo *node)
{
    nvs_mutex_init();
    osif_mutex_take(s_nvs_mutex, 0xFFFFFFFF);
    uint32_t count = 0;
    nvs_read_nodes(s_nodes_work_buf, &count);

    for (uint32_t i = 0; i < count; i++) {
        if (s_nodes_work_buf[i].addr == node->addr) {
            BLEMESH_LOG("Node 0x%04x already in NVS, skip\r\n", node->addr);
            osif_mutex_give(s_nvs_mutex);
            return;
        }
    }
    if (count >= MESH_NODES_MAX) {
        BLEMESH_LOG("NVS node table full (%d)\r\n", MESH_NODES_MAX);
        osif_mutex_give(s_nvs_mutex);
        return;
    }
    s_nodes_work_buf[count++] = *node;
    nvs_write_nodes(s_nodes_work_buf, count);
    matter_blemesh_node_inject(node);
    BLEMESH_LOG("Persisted and injected node 0x%04x [%s]\r\n",
                node->addr, node->name);
    osif_mutex_give(s_nvs_mutex);
}

void matter_blemesh_node_remove_persistent(uint16_t addr)
{
    nvs_mutex_init();
    osif_mutex_take(s_nvs_mutex, 0xFFFFFFFF);
    uint32_t count = 0;
    if (nvs_read_nodes(s_nodes_work_buf, &count) != 0) {
        osif_mutex_give(s_nvs_mutex);
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        if (s_nodes_work_buf[i].addr == addr) {
            s_nodes_work_buf[i] = s_nodes_work_buf[--count];
            nvs_write_nodes(s_nodes_work_buf, count);
            matter_blemesh_node_remove(addr);
            BLEMESH_LOG("Removed node 0x%04x from NVS\r\n", addr);
            osif_mutex_give(s_nvs_mutex);

            /* addr may itself be a group pseudo-node (BB01-registered group
             * address, see SPEC-mesh-bridge-gatt_v2.md sec. 4): remove the
             * group entity rather than treating it as a member. Otherwise
             * clean up any membership records for addr across all groups. */
            matter_blemesh_group_remove(addr);
            matter_blemesh_group_remove_member(addr);
            return;
        }
    }
    BLEMESH_LOG("Node 0x%04x not found in NVS\r\n", addr);
    osif_mutex_give(s_nvs_mutex);
}

void matter_blemesh_nodes_clear_persistent(void)
{
    nvs_mutex_init();
    osif_mutex_take(s_nvs_mutex, 0xFFFFFFFF);
    uint32_t count = 0;
    if (nvs_read_nodes(s_nodes_work_buf, &count) == 0 && count > 0) {
        /* Queue a remove for every node so the CCB task tears down each
         * dynamic endpoint.  Do this before clearing NVS so remove events
         * carry correct addresses. */
        for (uint32_t i = 0; i < count; i++) {
            matter_blemesh_node_remove(s_nodes_work_buf[i].addr);
            BLEMESH_LOG("Queue remove node 0x%04x\r\n", s_nodes_work_buf[i].addr);
        }
    }
    nvs_write_nodes(NULL, 0);
    osif_mutex_give(s_nvs_mutex);

    /* Wipe the group table too, so the bridge starts with an empty ledger. */
    matter_blemesh_group_sync(NULL, 0);
    BLEMESH_LOG("Cleared all nodes/groups from NVS (%u node(s) queued for removal)\r\n",
                (unsigned)count);
}

void matter_blemesh_node_list_nvs(void)
{
    nvs_mutex_init();
    osif_mutex_take(s_nvs_mutex, 0xFFFFFFFF);
    uint32_t count = 0;
    if (nvs_read_nodes(s_nodes_work_buf, &count) != 0 || count == 0) {
        printf("[BLEMESH] NVS node table is empty\r\n");
        osif_mutex_give(s_nvs_mutex);
        return;
    }
    printf("[BLEMESH] NVS nodes (%u):\r\n", (unsigned)count);
    for (uint32_t i = 0; i < count; i++) {
        uint16_t ep = matter_blemesh_get_endpoint_id(s_nodes_work_buf[i].addr);
        if (ep != 0xFFFF) {
            printf("  [%u] addr=0x%04x type=%u name=%-20s -> EP%u\r\n",
                   i, s_nodes_work_buf[i].addr, s_nodes_work_buf[i].device_type,
                   s_nodes_work_buf[i].name, ep);
        } else {
            printf("  [%u] addr=0x%04x type=%u name=%-20s -> (not active)\r\n",
                   i, s_nodes_work_buf[i].addr, s_nodes_work_buf[i].device_type,
                   s_nodes_work_buf[i].name);
        }
    }
    osif_mutex_give(s_nvs_mutex);
}

int matter_blemesh_node_list_get(MeshNodeInfo *out, uint32_t *count, uint32_t max)
{
    nvs_mutex_init();
    osif_mutex_take(s_nvs_mutex, 0xFFFFFFFF);
    uint32_t n = 0;
    int rc = nvs_read_nodes(s_nodes_work_buf, &n);
    if (rc != 0 || n == 0) {
        *count = 0;
        osif_mutex_give(s_nvs_mutex);
        return rc;
    }
    if (n > max) n = max;
    memcpy(out, s_nodes_work_buf, n * sizeof(MeshNodeInfo));
    *count = n;
    osif_mutex_give(s_nvs_mutex);
    return 0;
}

/*============================================================================*
 *                              Forward Declarations
 *============================================================================*/
static rtk_bt_evt_cb_ret_t matter_blemesh_stack_app_callback(uint8_t evt_code, void *param, uint32_t len);

#if defined(BT_MESH_ENABLE_GENERIC_ON_OFF_SERVER_MODEL) && BT_MESH_ENABLE_GENERIC_ON_OFF_SERVER_MODEL
static rtk_bt_evt_cb_ret_t matter_blemesh_generic_onoff_server_callback(uint8_t evt_code, void *param, uint32_t len);
#endif

/*============================================================================*
 *                              Mesh Stack Callback
 *============================================================================*/
static rtk_bt_evt_cb_ret_t matter_blemesh_stack_app_callback(uint8_t evt_code, void *param, uint32_t len)
{
    (void)len;

    switch (evt_code) {
    case RTK_BT_MESH_STACK_EVT_DEVICE_START_PROVED: {
        BLEMESH_LOG("Mesh stack is ready (provisioned node)\r\n");
        mesh_stack_ready = true;
        mesh_provisioned = true;
        matter_blemesh_load_nodes_from_nvs();
        break;
    }

    case RTK_BT_MESH_STACK_EVT_PROV_COMPLETE: {
        rtk_bt_mesh_stack_evt_prov_complete_t *prov_complete =
            (rtk_bt_mesh_stack_evt_prov_complete_t *)param;
        BLEMESH_LOG("Provisioning complete! Unicast addr: 0x%04x\r\n", prov_complete->unicast_addr);
        mesh_provisioned = true;
        matter_blemesh_load_nodes_from_nvs();
        break;
    }

    case RTK_BT_MESH_STACK_EVT_PROV_FAIL: {
        rtk_bt_mesh_stack_evt_prov_fail_t *prov_fail =
            (rtk_bt_mesh_stack_evt_prov_fail_t *)param;
        BLEMESH_LOG("Provisioning failed! reason: %d\r\n", prov_fail->fail_reason);
        break;
    }

    case RTK_BT_MESH_STACK_EVT_UNPROVISIONED_DEVICE:
        BLEMESH_LOG("Mesh stack ready: unprovisioned, waiting for provisioner\r\n");
        mesh_stack_ready = true;
        /* Do NOT inject nodes or allow sends until provisioned into a network */
        break;

    case RTK_BT_MESH_STACK_EVT_PROVISIONED_DEVICE:
        BLEMESH_LOG("Mesh stack ready: already provisioned\r\n");
        mesh_stack_ready = true;
        mesh_provisioned = true;
        matter_blemesh_load_nodes_from_nvs();
        break;

    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_UDB_DISPLAY:
        BLEMESH_LOG("Mesh unprovisioned beacon active\r\n");
        break;

    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_SNB_DISPLAY:
    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_PROV_DISPLAY:
    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_PROXY_DISPLAY:
        break;

    case RTK_BT_MESH_STACK_EVT_DF_CB:
        /* Directed Forwarding callback — not used by the bridge, ignore */
        break;

    default:
        BLEMESH_LOG("Unhandled mesh stack event: %d\r\n", evt_code);
        break;
    }

    return RTK_BT_EVT_CB_OK;
}

/*============================================================================*
 *                              Model Callbacks
 *============================================================================*/
#if defined(BT_MESH_ENABLE_GENERIC_ON_OFF_CLIENT_MODEL) && BT_MESH_ENABLE_GENERIC_ON_OFF_CLIENT_MODEL
static rtk_bt_evt_cb_ret_t matter_blemesh_generic_onoff_client_callback(uint8_t evt_code, void *param, uint32_t len)
{
    (void)len;
    switch (evt_code) {
    case RTK_BT_MESH_GENERIC_ONOFF_CLIENT_MODEL_EVT_STATUS: {
        rtk_bt_mesh_generic_onoff_client_evt_status_t *status =
            (rtk_bt_mesh_generic_onoff_client_evt_status_t *)param;
        BLEMESH_LOG("OnOff status from 0x%04x: %d\r\n", status->src, status->present_on_off);
        matter_blemesh_downlink_report(status->src, status->present_on_off);
        break;
    }
    default:
        break;
    }
    return RTK_BT_EVT_CB_OK;
}
#endif /* BT_MESH_ENABLE_GENERIC_ON_OFF_CLIENT_MODEL */

#if defined(BT_MESH_ENABLE_GENERIC_ON_OFF_SERVER_MODEL) && BT_MESH_ENABLE_GENERIC_ON_OFF_SERVER_MODEL
static rtk_bt_evt_cb_ret_t matter_blemesh_generic_onoff_server_callback(uint8_t evt_code, void *param, uint32_t len)
{
    (void)len;

    switch (evt_code) {
    case RTK_BT_MESH_GENERIC_ONOFF_SERVER_MODEL_EVT_GET: {
        rtk_bt_mesh_generic_onoff_server_evt_get_t *p_get =
            (rtk_bt_mesh_generic_onoff_server_evt_get_t *)param;
        BLEMESH_LOG("Generic OnOff Get\r\n");
        if (p_get->on_off) {
            *p_get->on_off = RTK_BT_MESH_GENERIC_OFF;
        }
        break;
    }

    case RTK_BT_MESH_GENERIC_ONOFF_SERVER_MODEL_EVT_SET: {
        rtk_bt_mesh_generic_onoff_server_evt_set_t *p_set =
            (rtk_bt_mesh_generic_onoff_server_evt_set_t *)param;
        BLEMESH_LOG("Generic OnOff Set: %d\r\n", p_set->on_off);
        /* Here you can forward the on/off state to bridged devices */
        break;
    }

    default:
        break;
    }

    return RTK_BT_EVT_CB_OK;
}
#endif /* BT_MESH_ENABLE_GENERIC_ON_OFF_SERVER_MODEL */

/*============================================================================*
 *                              Public API
 *============================================================================*/
void matter_blemesh_post_commissioning_init(void)
{
    BLEMESH_LOG("Reinitializing BLE as Mesh Device (post-commissioning)...\r\n");

    /* 1. Disable current BLE stack (Matter commissioning BLE) */
    matter_blemgr_deinit();

    /* 2. Register Mesh stack callback BEFORE rtk_bt_enable() */
    rtk_bt_evt_register_callback(RTK_BT_LE_GP_MESH_STACK, matter_blemesh_stack_app_callback);
    BLEMESH_LOG("Mesh stack callback registered\r\n");

    /* 3. Re-enable BLE with Mesh Device profile */
    BLEMESH_LOG("Calling ble_mesh_device_enable...\r\n");
    ble_mesh_device_enable();
    BLEMESH_LOG("ble_mesh_device_enable returned\r\n");

    /* 4. Register Generic OnOff Server model */
#if defined(BT_MESH_ENABLE_GENERIC_ON_OFF_SERVER_MODEL) && BT_MESH_ENABLE_GENERIC_ON_OFF_SERVER_MODEL
    {
        uint16_t ret = rtk_bt_evt_register_callback(
            RTK_BT_LE_GP_MESH_GENERIC_ONOFF_SERVER_MODEL,
            matter_blemesh_generic_onoff_server_callback);
        if (ret == 0) {
            BLEMESH_LOG("Generic OnOff Server model registered\r\n");
        } else {
            BLEMESH_LOG("Generic OnOff Server model registration failed: 0x%x\r\n", ret);
        }
    }
#endif

    /* 5. Register Generic OnOff Client model */
#if defined(BT_MESH_ENABLE_GENERIC_ON_OFF_CLIENT_MODEL) && BT_MESH_ENABLE_GENERIC_ON_OFF_CLIENT_MODEL
    {
        uint16_t ret = rtk_bt_evt_register_callback(
            RTK_BT_LE_GP_MESH_GENERIC_ONOFF_CLIENT_MODEL,
            matter_blemesh_generic_onoff_client_callback);
        if (ret == 0) {
            BLEMESH_LOG("Generic OnOff Client model registered\r\n");
        } else {
            BLEMESH_LOG("Generic OnOff Client model registration failed: 0x%x\r\n", ret);
        }
    }
#endif

    /* Enable device info display so the device advertises as unprovisioned */
    rkt_bt_mesh_stack_act_device_info_set_t dev_info = {
        .dev_info_dis = 0  /* 0 = enable device info display (unprovisioned beacon) */
    };
    rtk_bt_mesh_stack_set_device_info_display(&dev_info);

    BLEMESH_LOG("BLE Mesh post-commissioning init complete, waiting for stack ready event\r\n");

    matter_blemesh_gatt_service_init();
}

void matter_blemesh_onoff_set(uint16_t dst_addr, uint8_t on_off)
{
#if defined(BT_MESH_ENABLE_GENERIC_ON_OFF_CLIENT_MODEL) && BT_MESH_ENABLE_GENERIC_ON_OFF_CLIENT_MODEL
    if (!mesh_provisioned) {
        BLEMESH_LOG("OnOff set to 0x%04x ignored: not provisioned into mesh network\r\n", dst_addr);
        return;
    }
    rtk_bt_mesh_generic_onoff_client_act_set_t set = {0};
    set.dst           = dst_addr;
    set.on_off        = on_off ? RTK_BT_MESH_GENERIC_ON : RTK_BT_MESH_GENERIC_OFF;
    set.app_key_index = 0;
    set.optional      = false;
    set.ack           = false;

    uint16_t ret = rtk_bt_mesh_generic_onoff_client_set(&set);
    if (ret) {
        BLEMESH_LOG("OnOff set to 0x%04x failed: 0x%x\r\n", dst_addr, ret);
    } else {
        BLEMESH_LOG("OnOff set to 0x%04x: %d\r\n", dst_addr, on_off);
    }
#else
    (void)dst_addr;
    (void)on_off;
#endif
}

#endif /* CONFIG_BT_MESH_DEVICE_MATTER */
