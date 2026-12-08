/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 */

#include <platform_stdlib.h>
#include <platform_autoconf.h>
#include <basic_types.h>

#if defined(CONFIG_BT_MESH_DEVICE_MATTER) && CONFIG_BT_MESH_DEVICE_MATTER

#include <matter_blemesh_node_table.h>
#include <matter_blemesh_common.h>

#define BRIDGE_AT_LOG(...)  printf("[AT+BLEMESHBRIDGE] " __VA_ARGS__)

static void print_usage(void)
{
    printf("Usage:\r\n");
    printf("  AT+BLEMESHBRIDGE=add,<addr>,<type>[,<name>]  add node (type 0=onoff)\r\n");
    printf("  AT+BLEMESHBRIDGE=del,<addr>                  remove node\r\n");
    printf("  AT+BLEMESHBRIDGE=clear                       remove all nodes/groups and teardown all endpoints (no Matter factory reset)\r\n");
    printf("  AT+BLEMESHBRIDGE=list                        show NVS nodes\r\n");
}

/* argv[0] is reserved NULL by the AT framework; real args start at argv[1] */
void fBLEMESHBRIDGE(u16 argc, char *argv[])
{
    if (argc < 2 || argv[1] == NULL) {
        print_usage();
        return;
    }

    if (strcmp(argv[1], "add") == 0) {
        if (argc < 4) {
            BRIDGE_AT_LOG("add requires addr and type\r\n");
            return;
        }
        MeshNodeInfo node;
        node.addr        = (uint16_t)strtol(argv[2], NULL, 16);
        node.device_type = (uint8_t)atoi(argv[3]);
        if (argc >= 5 && argv[4] != NULL) {
            strncpy(node.name, argv[4], sizeof(node.name) - 1);
            node.name[sizeof(node.name) - 1] = '\0';
        } else {
            snprintf(node.name, sizeof(node.name), "MeshNode_0x%04x", node.addr);
        }
        matter_blemesh_node_add_persistent(&node);

    } else if (strcmp(argv[1], "del") == 0) {
        if (argc < 3) {
            BRIDGE_AT_LOG("del requires addr\r\n");
            return;
        }
        uint16_t addr = (uint16_t)strtol(argv[2], NULL, 16);
        matter_blemesh_node_remove_persistent(addr);

    } else if (strcmp(argv[1], "clear") == 0) {
        matter_blemesh_nodes_clear_persistent();

    } else if (strcmp(argv[1], "list") == 0) {
        matter_blemesh_node_list_nvs();

    } else {
        print_usage();
    }
}

#endif /* CONFIG_BT_MESH_DEVICE_MATTER */
