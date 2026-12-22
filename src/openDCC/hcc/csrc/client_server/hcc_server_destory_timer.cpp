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
#include "hcc_server_destory_timer.h"

#include "client_server/hcc_server_o2o_communicator.h"
#include "client_server/hcc_server_o2o_tunnel.h"
#include "mf_monotonic_time.h"

namespace ock {
namespace openDCC {
HccServerO2OConnectTimer::HccServerO2OConnectTimer(const HccServerO2OCommunicatorPtr &comm,
                                                   const HccServerO2OTunnelPtr &tunnel, uint64_t timeoutMs)
    : TimerEntry(mf::MonotonicTime::TimeUs() + Ms2Us(timeoutMs)), server_(comm), tunnel_(tunnel),
      timeoutUs_(Ms2Us(timeoutMs))
{}

void HccServerO2OConnectTimer::Execute() noexcept
{
    /* step1: check comm and tunnel */
    if (UNLIKELY(server_ == nullptr || tunnel_ == nullptr)) {
        HCC_LOG_WARN("Connect timer skipped as server or tunnel is null");
        return;
    }

    /* step2: remove the issued connect, it means the connect is still pending when removed successfully */
    uint64_t tunnelId = tunnel_->Id();
    ExternalConnectionHandlerPtr tmpHandler;
    Result result = server_->RemoveIssuedConnect(tunnelId, tmpHandler);
    if (result != HCC_OK) {
        HCC_LOG_DEBUG("Connect timer skipped as issued connect is removed, tunnel id(" << tunnelId << "), result("
                                                                                       << result << ")");
        return;
    }

    /* step3: connect timed out, create the destroy timer and enqueue it */
    TimerEntryPtr destroyTimer =
        mf::MakeRef<HccServerO2OTunnelDestroyTimer>(server_, tunnel_, TUNNEL_DESTROY_DELAY_MS).Get();
    if (destroyTimer != nullptr && TimerManager::Instance().Enqueue(destroyTimer)) {
        return;
    }

    /* step4: failed to add the timer, uninit the tunnel directly */
    HCC_LOG_INFO("Destroy timer enqueue failed, uninit the tunnel directly, tunnel id(" << tunnelId << ")");
    tunnel_->UnInit(0);
}

HccServerO2OTunnelDisconnectTimer::HccServerO2OTunnelDisconnectTimer(const HccServerO2OCommunicatorPtr &comm,
                                                                     const HccServerO2OTunnelPtr &tunnel,
                                                                     uint64_t timeoutMs)
    : TimerEntry(mf::MonotonicTime::TimeUs() + Ms2Us(timeoutMs)), server_(comm), tunnel_(tunnel),
      timeoutUs_(Ms2Us(timeoutMs))
{}

void HccServerO2OTunnelDisconnectTimer::Execute() noexcept
{
    /* step1: check comm and tunnel */
    if (UNLIKELY(server_ == nullptr || tunnel_ == nullptr)) {
        HCC_LOG_WARN("Disconnect timer skipped as server or tunnel is null");
        return;
    }

    /* step2: get the tunnel id and remove the issued disconnect */
    uint64_t tunnelId = tunnel_->Id();
    ExternalConnectionHandlerPtr tmpHandler;
    Result result = server_->RemoveIssuedDisconnect(tunnelId, tmpHandler);
    if (result != HCC_OK) {
        HCC_LOG_DEBUG("Disconnect timer skipped as issued disconnect is removed, tunnel id(" << tunnelId << "), result("
                                                                                             << result << ")");
        return;
    }

    /* step3: no disconnect confirm received in time, create the destroy timer and enqueue it */
    TimerEntryPtr destroyTimer =
        mf::MakeRef<HccServerO2OTunnelDestroyTimer>(server_, tunnel_, TUNNEL_DESTROY_DELAY_MS).Get();
    if (destroyTimer != nullptr && TimerManager::Instance().Enqueue(destroyTimer)) {
        return;
    }

    /* step4: failed to add the timer, uninit the tunnel directly */
    HCC_LOG_INFO("Destroy timer enqueue failed, uninit the tunnel directly, tunnel id(" << tunnelId << ")");
    tunnel_->UnInit(0);
}

HccServerO2OTunnelDestroyTimer::HccServerO2OTunnelDestroyTimer(const HccServerO2OCommunicatorPtr &comm,
                                                               const HccServerO2OTunnelPtr &tunnel, uint64_t timeoutMs)
    : TimerEntry(mf::MonotonicTime::TimeUs() + Ms2Us(timeoutMs)), server_(comm), tunnel_(tunnel),
      timeoutUs_(Ms2Us(timeoutMs))
{}

void HccServerO2OTunnelDestroyTimer::Execute() noexcept
{
    /* step1: check server and tunnel */
    if (UNLIKELY(server_ == nullptr || tunnel_ == nullptr)) {
        HCC_LOG_WARN("Destroy timer skipped as server or tunnel is null");
        return;
    }

    /* step2: destroy tunnel */
    uint64_t tunnelId = tunnel_->Id();
    server_->DestroyTunnel(tunnel_.Get(), 0);
    HCC_LOG_DEBUG("Destroy timer destroyed tunnel, tunnel id(" << tunnelId << ")");
}
} // namespace openDCC
} // namespace ock
