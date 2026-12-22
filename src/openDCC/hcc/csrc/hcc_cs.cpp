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
/**
 * @file hcc_cs.cpp
 * @brief Implementation of the HCC client-server APIs.
 */

#include "hcc_cs.h"
#include "common/hcc_common_includes.h"
#include "hcc_types_tunnel.h"

#include <cstring>

namespace ock {
namespace openDCC {
#ifdef __cplusplus
extern "C" {
#endif

void HCC_API hcc_server_options_init(hcc_server_options_t *options)
{
    /* step1: check param */
    HCC_ASSERT_MSG_NO_RETURN(options != nullptr, "Init server options failed as param(options) is null");

    /* step2: set default value */
    (void)memset(options, 0, sizeof(*options));
    options->port = 9011;
    options->end_port = 9111;
    options->auto_find_port = false;
    options->dont_listen = false;
    hcc_options_t &innerOptions = options->options;
    innerOptions.mode = TM_ONE_2_ONE;
    innerOptions.enable_profiling = true;
    innerOptions.device_selection.ip_mask = nullptr;
    innerOptions.cq_count_per_device = 1;
    innerOptions.cq_callback = nullptr;
    innerOptions.cq_depth = 10240;
    innerOptions.cq_event_poll = true;
    innerOptions.post_wr_for_write_imm = false;
    innerOptions.tunnel_service_level = 0;
    innerOptions.tunnel_sq_depth = 1024;
    innerOptions.tunnel_rq_depth = 2048;
    innerOptions.tunnel_timeout_factor = 0;
    innerOptions.links_count_per_tunnel = 1;
    innerOptions.flags = 0;
}

hcc_server_t HCC_API hcc_server_create(PROTOCOL protocol, const char *vendor, hcc_server_options_t *options)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(protocol != 0, "Create server communicator failed as param(protocol) is 0", nullptr);
    HCC_ASSERT_MSG_RETURN(vendor != nullptr, "Create server communicator failed as param(vendor) is null", nullptr);
    HCC_ASSERT_MSG_RETURN(options != nullptr, "Create server communicator failed as param(options) is null", nullptr);

    /* step2: initialize the hcc module, the server is started with the listen ip and port in options */
    HccInitOptions initOptions{protocol, vendor, 0};
    Result result = Hcc::Instance().Init(initOptions);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Create server communicator failed as hcc init failed, protocol("
                      << protocol << "), vendor(" << vendor << "), result(" << result << ")");
        return nullptr;
    }

    /* step3: create the server communicator, it starts its own tcp server with the listen options */
    HccCommunicatorOptions commOptions = MakeCommunicatorOptions(*options, protocol, vendor);
    hcc_server_t handle = nullptr;
    result = Hcc::Instance().CreateServerCommunicator(commOptions, &handle);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Create server communicator failed as create communicator failed, mode("
                      << options->options.mode << "), result(" << result << ")");
        return nullptr;
    }

    /* step4: return the server handle */
    return handle;
}

void HCC_API hcc_server_destroy(hcc_server_t svr_handle, uint32_t flags)
{
    /* step1: check param */
    HCC_ASSERT_MSG_NO_RETURN(svr_handle != nullptr, "Destroy server communicator failed as param(svr_handle) is null");

    /* step2: call Hcc to destory server communicator */
    Hcc::Instance().DestroyServerCommunicator(svr_handle, flags);
}

int32_t HCC_API hcc_server_register_tunnel_handler(hcc_server_t svr_handle, uint32_t flags, uint64_t ctx,
                                                   void (*callback)(hcc_tunnel_t tunnel_handle, uint64_t ctx,
                                                                    int32_t type))
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(svr_handle != nullptr, "Register handler failed as param(svr_handle) is null",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(callback != nullptr, "Register handler failed as param(callback) is null", HCC_INVALID_PARAM);

    /* step2: lookup communicator */
    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupServerCommunicator(svr_handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Register tunnel handler failed as communicator not found, handle(" << svr_handle << "), result("
                                                                                          << result << ")");
        return result != HCC_OK ? result : HCC_NOT_FOUND;
    }

    /* step3: call communicator to register handler and return */
    return communicator->RegisterTunnelHandler(flags, ctx, callback);
}

int32_t HCC_API hcc_server_memory_register(hcc_server_t svr_handle, hcc_mem_segment_t *segment, uint32_t flags)
{
    HCC_ASSERT_MSG_RETURN(svr_handle != nullptr, "Register memory failed as param(svr_handle) is null",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(segment != nullptr, "Register memory failed as param(segment) is null", HCC_INVALID_PARAM);

    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupServerCommunicator(svr_handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Register memory failed as communicator not found, handle(" << svr_handle << "), result("
                                                                                  << result << ")");
        return result != HCC_OK ? result : HCC_NOT_FOUND;
    }

    return communicator->RegisterSegment(segment, flags);
}

void HCC_API hcc_server_memory_unregister(hcc_server_t svr_handle, hcc_mem_segment_t *segment, uint32_t flags)
{
    HCC_ASSERT_MSG_NO_RETURN(svr_handle != nullptr, "Unregister memory failed as param(svr_handle) is null");
    HCC_ASSERT_MSG_NO_RETURN(segment != nullptr, "Unregister memory failed as param(segment) is null");

    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupServerCommunicator(svr_handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Unregister memory failed as communicator not found, handle(" << svr_handle << "), result("
                                                                                    << result << ")");
        return;
    }

    communicator->UnregisterSegment(segment, flags);
}

hcc_tunnel_t HCC_API hcc_tunnel_connect(hcc_server_t svr_handle, char *peer_server_url, uint32_t timeout_ms,
                                        hcc_tunnel_options_t *options)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(svr_handle != nullptr, "Connect tunnel failed as param(svr_handle) is null", nullptr);
    HCC_ASSERT_MSG_RETURN(peer_server_url != nullptr, "Connect tunnel failed as param(peer_server_url) is null",
                          nullptr);
    HCC_ASSERT_MSG_RETURN(options != nullptr, "Connect tunnel failed as param(options) is null", nullptr);

    /* step2: lookup the server communicator */
    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupServerCommunicator(svr_handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel failed as communicator not found, url(" << peer_server_url << "), result("
                                                                              << result << ")");
        return nullptr;
    }

    /* step3: create the tunnel */
    HccTunnelPtr tunnel;
    result = communicator->CreateTunnel(options, tunnel);
    if (UNLIKELY(result != HCC_OK || tunnel == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel failed as create tunnel failed, url(" << peer_server_url << "), result(" << result
                                                                            << ")");
        return nullptr;
    }

    /* step4: connect the tunnel */
    result = communicator->ConnectTunnel(peer_server_url, timeout_ms, options->flags, tunnel);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Connect tunnel failed as connect failed, tunnel id("
                      << tunnel->Id() << "), url(" << peer_server_url << "), result(" << result << ")");
        communicator->DestroyTunnel(tunnel.Get(), 0);
        return nullptr;
    }

    return tunnel.Get();
}

hcc_tunnel_t HCC_API hcc_tunnel_connect_async(hcc_server_t svr_handle, char *peer_server_url, uint32_t timeout_ms,
                                              hcc_tunnel_options_t *options, uint64_t ctx,
                                              void (*callback)(hcc_tunnel_t tunnel_handle, uint64_t ctx,
                                                               int32_t result))
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(svr_handle != nullptr, "Connect tunnel async failed as param(svr_handle) is null", nullptr);
    HCC_ASSERT_MSG_RETURN(peer_server_url != nullptr, "Connect tunnel async failed as param(peer_server_url) is null",
                          nullptr);
    HCC_ASSERT_MSG_RETURN(options != nullptr, "Connect tunnel async failed as param(options) is null", nullptr);
    HCC_ASSERT_MSG_RETURN(callback != nullptr, "Connect tunnel async failed as param(callback) is null", nullptr);

    /* step2: lookup the server communicator */
    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupServerCommunicator(svr_handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel async failed as communicator not found, url(" << peer_server_url << "), result("
                                                                                    << result << ")");
        return nullptr;
    }

    /* step3: create and connect the tunnel asynchronously */
    HccTunnelPtr tunnel;
    result = communicator->ConnectTunnelAsync(peer_server_url, timeout_ms, options->flags, ctx, callback, tunnel);
    if (UNLIKELY(result != HCC_OK || tunnel == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel async failed as connect failed, url(" << peer_server_url << "), result(" << result
                                                                            << ")");
        return nullptr;
    }

    return tunnel.Get();
}

void HCC_API hcc_tunnel_disconnect(hcc_tunnel_t tunnel_handle, uint32_t flags)
{
    /* step1: check param */
    HCC_ASSERT_MSG_NO_RETURN(tunnel_handle != nullptr, "Disconnect tunnel failed as param(tunnel_handle) is null");

    /* step2: convert to HccTunnel */
    auto *tunnel = static_cast<HccTunnel *>(tunnel_handle);

    /* step3: get communicator by HccTunnel and call disconnect tunnel */
    HccCommunicatorPtr communicator = tunnel->Communicator();
    if (UNLIKELY(communicator == nullptr)) {
        HCC_LOG_ERROR("Disconnect tunnel failed as communicator is null, handle(" << tunnel_handle << ")");
        return;
    }

    HccTunnelPtr tunnelPtr(tunnel);
    communicator->DisconnectTunnel(tunnelPtr, flags);
}

int32_t HCC_API hcc_tunnel_disconnect_async(hcc_tunnel_t tunnel_handle, uint32_t flags, uint64_t ctx,
                                            void (*callback)(hcc_tunnel_t tunnel_handle, uint64_t ctx, int32_t result))
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(tunnel_handle != nullptr, "Disconnect tunnel async failed as param(tunnel_handle) is null",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(callback != nullptr, "Disconnect tunnel async failed as param(callback) is null",
                          HCC_INVALID_PARAM);

    /* step2: convert to HccTunnel */
    auto *tunnel = static_cast<HccTunnel *>(tunnel_handle);

    /* step3: get communicator by HccTunnel and call disconnect tunnel async */
    HccCommunicatorPtr communicator = tunnel->Communicator();
    if (UNLIKELY(communicator == nullptr)) {
        HCC_LOG_ERROR("Disconnect tunnel async failed as communicator is null, handle(" << tunnel_handle << ")");
        return HCC_NOT_FOUND;
    }

    HccTunnelPtr tunnelPtr(tunnel);
    return communicator->DisconnectTunnelAsync(tunnelPtr, flags, ctx, callback);
}

#ifdef __cplusplus
}
#endif
} // namespace openDCC
} // namespace ock
