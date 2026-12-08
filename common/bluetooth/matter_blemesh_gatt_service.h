/*
 *    Copyright(c) 2025, Realtek Semiconductor Corporation. All rights reserved.
 *    SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATTER_BLEMESH_GATT_SERVICE_H
#define MATTER_BLEMESH_GATT_SERVICE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register BB01~BB04, BB07 GATT service.  Called once from matter_blemesh_post_commissioning_init(). */
void matter_blemesh_gatt_service_init(void);

#ifdef __cplusplus
}
#endif

#endif /* MATTER_BLEMESH_GATT_SERVICE_H */
