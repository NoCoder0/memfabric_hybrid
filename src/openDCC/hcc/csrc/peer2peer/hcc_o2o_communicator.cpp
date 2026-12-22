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
 * @file hcc_o2o_communicator.cpp
 * @brief Implementation of the internal one-to-one communicator.
 */

#include "hcc_o2o_communicator.h"
#include "hcc_types_tunnel.h"

namespace ock {
namespace openDCC {
Result HccO2OCommunicator::Init(const HccCommunicatorOptions &options) noexcept
{
    (void)options;
    return HCC_OK;
}

void HccO2OCommunicator::UnInit(uint32_t flags) noexcept
{
    (void)flags;
}

Result HccO2OCommunicator::CreateTunnel(hcc_tunnel_options_t *options, HccTunnelPtr &tunnel)
{
    (void)options;
    (void)tunnel;
    return HCC_OK;
}

Result HccO2OCommunicator::LookupTunnel(hcc_tunnel_t tunnel, HccTunnelPtr &out) noexcept
{
    (void)tunnel;
    (void)out;
    return HCC_OK;
}

void HccO2OCommunicator::DestroyTunnel(hcc_tunnel_t tunnel, uint32_t flags) noexcept
{
    (void)tunnel;
    (void)flags;
}

Result HccO2OCommunicator::RegisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept
{
    (void)segment;
    (void)flags;
    return HCC_OK;
}

void HccO2OCommunicator::UnregisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept
{
    (void)segment;
    (void)flags;
}
Result HccO2OCommunicator::RegisterTunnelHandler(uint32_t flags, uint64_t ctx, HccServerTunnelHandler handler)
{
    (void)flags;
    (void)ctx;
    (void)handler;

    /* step1: log not supported error */
    HCC_LOG_ERROR("Register tunnel handler is not supported by p2p communicator, id(" << Id() << ")");

    /* step2: return error */
    return HCC_ERROR;
}

Result HccO2OCommunicator::ConnectTunnel(char *url, uint32_t timeoutMs, uint32_t flags, HccTunnelPtr &outTunnel)
{
    (void)url;
    (void)outTunnel;
    (void)timeoutMs;
    (void)flags;

    /* step1: log not supported error */
    HCC_LOG_ERROR("Connect tunnel is not supported by p2p communicator, id(" << Id() << ")");

    /* step2: return error */
    return HCC_ERROR;
}

Result HccO2OCommunicator::ConnectTunnelAsync(const std::string &url, uint32_t timeoutMs, uint32_t flags,
                                              uint64_t ctx, HccServerAsyncConnectionHandler handler,
                                              HccTunnelPtr &outTunnel)
{
    (void)url;
    (void)timeoutMs;
    (void)flags;
    (void)ctx;
    (void)handler;
    (void)outTunnel;

    /* step1: log not supported error */
    HCC_LOG_ERROR("Connect tunnel async is not supported by p2p communicator, id(" << Id() << ")");

    /* step2: return error */
    return HCC_ERROR;
}

void HccO2OCommunicator::DisconnectTunnel(HccTunnelPtr &tunnel, uint32_t flags)
{
    (void)tunnel;
    (void)flags;
    HCC_LOG_ERROR("Disconnect tunnel is not supported by p2p communicator, id(" << Id() << ")");
}

Result HccO2OCommunicator::DisconnectTunnelAsync(HccTunnelPtr &tunnel, uint32_t flags, uint64_t ctx,
                                                 HccServerAsyncConnectionHandler handler)
{
    (void)tunnel;
    (void)flags;
    (void)ctx;
    (void)handler;

    /* step1: log not supported error */
    HCC_LOG_ERROR("Disconnect tunnel async is not supported by p2p communicator, id(" << Id() << ")");

    /* step2: return error */
    return HCC_ERROR;
}

} // namespace openDCC
} // namespace ock
