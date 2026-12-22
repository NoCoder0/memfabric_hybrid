/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * MemFabric_Hybrid is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *          http://license.coscl.org.cn/MulanPSL2
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 */
#ifndef MF_OPENDCC_HCC_CS_H
#define MF_OPENDCC_HCC_CS_H

#include "hcc_def.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the options with default values
 *
 * @param options          [in/out] options to be initialized, must not be null
 */
void hcc_server_options_init(hcc_server_options_t *options);

/**
 * @brief Create an HCC (Host Centric Communicator) in server mode
 *
 * @param options          [in] options initialized by hcc_server_options_init
 * @return handle of the server, null if failed
 */
hcc_server_t hcc_server_create(PROTOCOL protocol, const char *vendor, hcc_server_options_t *options);

/**
 * @brief Destroy the HCC (Host Centric Communicator) in server mode and release all resources
 *
 * @param svr_handle       [in] server handle created by hcc_server_create
 * @param flags            [in] optional flags, should be 0 currently
 */
void hcc_server_destroy(hcc_server_t svr_handle, uint32_t flags);

/**
 * @brief Register the tunnel event handler for the HCC (Host Centric Communicator) in server mode
 *
 * @param svr_handle       [in] server handle created by hcc_server_create
 * @param flags            [in] optional flags, should be 0 currently
 * @param ctx              [in] user context passed back to the callback
 * @param callback         [in] callback invoked with the tunnel handle, user context and tunnel event type
 * @return HCC_OK if successful, negative error code if failed
 */
int32_t hcc_server_register_tunnel_handler(hcc_server_t svr_handle, uint32_t flags, uint64_t ctx,
                                           void (*callback)(hcc_tunnel_t tunnel_handle, uint64_t ctx, int32_t type));

/**
 * @brief Register a memory segment to the HCC (Host Centric Communicator) in server mode
 *
 * @param svr_handle       [in] server handle created by hcc_server_create
 * @param segment          [in,out] memory segment to be registered, the key fields are filled by this call
 * @param flags            [in] optional flags, should be 0 currently
 * @return HCC_OK if successful, negative error code if failed
 */
int32_t hcc_server_memory_register(hcc_server_t svr_handle, hcc_mem_segment_t *segment, uint32_t flags);

/**
 * @brief Unregister a memory segment from the HCC (Host Centric Communicator) in server mode
 *
 * @param svr_handle       [in] server handle created by hcc_server_create
 * @param segment          [in] memory segment to be unregistered
 * @param flags            [in] optional flags, should be 0 currently
 */
void hcc_server_memory_unregister(hcc_server_t svr_handle, hcc_mem_segment_t *segment, uint32_t flags);

/**
 * @brief Create a tunnel and connect to the peer by the given URL
 *
 * @param svr_handle       [in] server handle created by hcc_server_create
 * @param peer_server_url  [in] URL of the peer server url
 * @param timeout_ms       [in] connect timeout in milliseconds
 * @param options          [in] options initialized by hcc_tunnel_options_init
 * @return tunnel handle if successful, null if failed
 */
hcc_tunnel_t hcc_tunnel_connect(hcc_server_t svr_handle, char *peer_server_url, uint32_t timeout_ms,
                                hcc_tunnel_options_t *options);

/**
 * @brief Create a tunnel and connect to the peer asynchronously, report the result through the callback
 *
 * @param svr_handle       [in] server handle created by hcc_server_create
 * @param peer_server_url  [in] URL of the peer server url
 * @param timeout_ms       [in] connect timeout in milliseconds
 * @param options          [in] options initialized by hcc_tunnel_options_init
 * @param ctx              [in] user context passed back to the callback
 * @param callback         [in] callback invoked with the tunnel handle and user context
 * @return tunnel handle if successful, null if failed
 */
hcc_tunnel_t hcc_tunnel_connect_async(hcc_server_t svr_handle, char *peer_server_url, uint32_t timeout_ms,
                                      hcc_tunnel_options_t *options, uint64_t ctx,
                                      void (*callback)(hcc_tunnel_t tunnel_handle, uint64_t ctx, int32_t result));

/**
 * @brief Disconnect the tunnel
 *
 * @param tunnel_handle    [in] tunnel handle
 * @param flags            [in] optional flags, should be 0 currently
 */
void hcc_tunnel_disconnect(hcc_tunnel_t tunnel_handle, uint32_t flags);

/**
 * @brief Disconnect the tunnel asynchronously and report the result through the callback
 *
 * @param tunnel_handle    [in] tunnel handle
 * @param flags            [in] optional flags, should be 0 currently
 * @param ctx              [in] user context passed back to the callback
 * @param callback         [in] callback invoked with the tunnel handle, user context and disconnect result
 * @return HCC_OK if successful, negative error code if failed
 */
int32_t hcc_tunnel_disconnect_async(hcc_tunnel_t tunnel_handle, uint32_t flags, uint64_t ctx,
                                    void (*callback)(hcc_tunnel_t tunnel_handle, uint64_t ctx, int32_t result));

#ifdef __cplusplus
}
#endif

#endif // MF_OPENDCC_HCC_CS_H
