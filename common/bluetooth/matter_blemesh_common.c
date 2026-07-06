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
#include <matter_blemgr_common.h>

extern int ble_mesh_device_enable(void);

/*============================================================================*
 *                              Logging
 *============================================================================*/
#define BLEMESH_LOG(...)  printf("[BLEMESH] " __VA_ARGS__)

static volatile bool mesh_stack_ready = false;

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
        break;
    }

    case RTK_BT_MESH_STACK_EVT_PROV_COMPLETE: {
        rtk_bt_mesh_stack_evt_prov_complete_t *prov_complete =
            (rtk_bt_mesh_stack_evt_prov_complete_t *)param;
        BLEMESH_LOG("Provisioning complete! Unicast addr: 0x%04x\r\n", prov_complete->unicast_addr);
        break;
    }

    case RTK_BT_MESH_STACK_EVT_PROV_FAIL: {
        rtk_bt_mesh_stack_evt_prov_fail_t *prov_fail =
            (rtk_bt_mesh_stack_evt_prov_fail_t *)param;
        BLEMESH_LOG("Provisioning failed! reason: %d\r\n", prov_fail->fail_reason);
        break;
    }

    case RTK_BT_MESH_STACK_EVT_UNPROVISIONED_DEVICE:
        BLEMESH_LOG("Mesh stack ready: unprovisioned, sending beacon\r\n");
        mesh_stack_ready = true;
        break;

    case RTK_BT_MESH_STACK_EVT_PROVISIONED_DEVICE:
        BLEMESH_LOG("Mesh stack ready: already provisioned\r\n");
        mesh_stack_ready = true;
        break;

    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_UDB_DISPLAY:
        BLEMESH_LOG("Mesh unprovisioned beacon active\r\n");
        break;

    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_SNB_DISPLAY:
    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_PROV_DISPLAY:
    case RTK_BT_MESH_STACK_EVT_DEVICE_INFO_PROXY_DISPLAY:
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

    /* 3. Re-enable BLE with Mesh Device profile */
    ble_mesh_device_enable();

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

    /* Enable device info display so the device advertises as unprovisioned */
    rkt_bt_mesh_stack_act_device_info_set_t dev_info = {
        .dev_info_dis = 0  /* 0 = enable device info display (unprovisioned beacon) */
    };
    rtk_bt_mesh_stack_set_device_info_display(&dev_info);

    BLEMESH_LOG("BLE Mesh post-commissioning init complete, waiting for stack ready event\r\n");
}

#endif /* CONFIG_BT_MESH_DEVICE_MATTER */
