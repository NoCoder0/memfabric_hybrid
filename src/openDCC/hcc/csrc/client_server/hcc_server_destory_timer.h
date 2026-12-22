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
#ifndef MF_OPENDCC_HCC_SERVER_DESTORY_TIMER_H
#define MF_OPENDCC_HCC_SERVER_DESTORY_TIMER_H

#include "common/genetty_timer_manager.h"
#include "hcc_types_tunnel.h"
#include "hcc_types_server.h"

namespace ock {
namespace openDCC {

constexpr uint64_t TUNNEL_CONNECT_TIMEOUT_MS = 5ULL * 1000ULL;             /* 5 seconds */
constexpr uint64_t TUNNEL_DISCONNECT_TIMEOUT_MS = 1ULL * 1000ULL;          /* 1 second */
constexpr uint64_t TUNNEL_DESTROY_DELAY_MS = 5ULL * 1000ULL;               /* 5 seconds */

class HccServerO2OConnectTimer final : public TimerEntry {
public:
    HccServerO2OConnectTimer(const HccServerO2OCommunicatorPtr &comm, const HccServerO2OTunnelPtr &tunnel,
                             uint64_t timeoutMs);
    void Execute() noexcept override;

private:
    HccServerO2OCommunicatorPtr server_;
    HccServerO2OTunnelPtr tunnel_;
    uint64_t timeoutUs_ = 0;
};

class HccServerO2OTunnelDisconnectTimer final : public TimerEntry {
public:
    HccServerO2OTunnelDisconnectTimer(const HccServerO2OCommunicatorPtr &comm, const HccServerO2OTunnelPtr &tunnel,
                                      uint64_t timeoutMs);
    void Execute() noexcept override;

private:
    HccServerO2OCommunicatorPtr server_;
    HccServerO2OTunnelPtr tunnel_;
    uint64_t timeoutUs_ = 0;
};

class HccServerO2OTunnelDestroyTimer final : public TimerEntry {
public:
    HccServerO2OTunnelDestroyTimer(const HccServerO2OCommunicatorPtr &comm, const HccServerO2OTunnelPtr &tunnel,
                                   uint64_t timeoutMs);
    void Execute() noexcept override;

private:
    HccServerO2OCommunicatorPtr server_;
    HccServerO2OTunnelPtr tunnel_;
    uint64_t timeoutUs_ = 0;
};
} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_SERVER_DESTORY_TIMER_H
