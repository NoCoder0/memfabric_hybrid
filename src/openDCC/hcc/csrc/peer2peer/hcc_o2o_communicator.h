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
 * @file hcc_o2o_communicator.h
 * @brief Internal one-to-one communicator of the HCC point-to-point path.
 */
#ifndef MF_OPENDCC_HCC_O2O_COMMUNICATOR_H
#define MF_OPENDCC_HCC_O2O_COMMUNICATOR_H

#include "hcc_types.h"

namespace ock {
namespace openDCC {
class HccO2OCommunicator final : public HccCommunicator {
public:
    Result Init(const HccCommunicatorOptions &options) noexcept override;
    void UnInit(uint32_t flags) noexcept override;

    Result CreateTunnel(hcc_tunnel_options_t *options, HccTunnelPtr &tunnel) override;
    Result LookupTunnel(hcc_tunnel_t tunnel, HccTunnelPtr &out) noexcept override;
    void DestroyTunnel(hcc_tunnel_t tunnel, uint32_t flags) noexcept override;

    Result RegisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept override;
    void UnregisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept override;

    Result RegisterTunnelHandler(uint32_t flags, uint64_t ctx, HccServerTunnelHandler handler) override;
    Result ConnectTunnel(char *url, uint32_t timeoutMs, uint32_t flags, HccTunnelPtr &outTunnel) override;
    Result ConnectTunnelAsync(const std::string &url, uint32_t timeoutMs, uint32_t flags, uint64_t ctx,
                              HccServerAsyncConnectionHandler handler, HccTunnelPtr &outTunnel) override;
    void DisconnectTunnel(HccTunnelPtr &tunnel, uint32_t flags) override;
    Result DisconnectTunnelAsync(HccTunnelPtr &tunnel, uint32_t flags, uint64_t ctx,
                                 HccServerAsyncConnectionHandler handler) override;
};
} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_O2O_COMMUNICATOR_H
