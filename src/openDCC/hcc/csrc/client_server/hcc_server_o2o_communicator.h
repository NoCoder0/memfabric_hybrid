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
#ifndef MF_OPENDCC_HCC_SERVER_O2O_COMMUNICATOR_H
#define MF_OPENDCC_HCC_SERVER_O2O_COMMUNICATOR_H

#include <vector>

#include "hcc_types.h"
#include "hcc_cqe_harvester_single.h"
#include "hcc_types_tunnel.h"
#include "hcc_server_client.h"
#include "hcc_server_messages.h"

namespace ock {
namespace openDCC {
class HccServerO2OCommunicator : public HccCommunicator {
public:
    /* init the communicator and start its tcp server */
    Result Init(const HccCommunicatorOptions &options) noexcept override;
    /* uninit the communicator and stop its tcp server */
    void UnInit(uint32_t flags) noexcept override;

    /* tunnel management */
    Result CreateTunnel(hcc_tunnel_options_t *options, HccTunnelPtr &tunnel) override;
    Result LookupTunnel(hcc_tunnel_t tunnel, HccTunnelPtr &out) noexcept override;
    void DestroyTunnel(hcc_tunnel_t tunnel, uint32_t flags) noexcept override;

    /* memory registration */
    Result RegisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept override;
    void UnregisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept override;

    /* register the tunnel event handler */
    Result RegisterTunnelHandler(uint32_t flags, uint64_t ctx, HccServerTunnelHandler handler) override;

    /* connect and disconnect the tunnel */
    Result ConnectTunnel(char *url, uint32_t timeoutMs, uint32_t flags, HccTunnelPtr &outTunnel) override;
    void DisconnectTunnel(HccTunnelPtr &tunnel, uint32_t flags) override;
    Result ConnectTunnelAsync(const std::string &url, uint32_t timeoutMs, uint32_t flags, uint64_t ctx,
                              HccServerAsyncConnectionHandler handler, HccTunnelPtr &outTunnel) override;
    Result DisconnectTunnelAsync(HccTunnelPtr &tunnel, uint32_t flags, uint64_t ctx,
                                 HccServerAsyncConnectionHandler handler) override;

protected:
    /* handle client connected */
    Result OnClientConnected2Server(const TcpSocketPtr &socket) noexcept;
    /* handle peer socket message */
    Result OnPeerMessage(const TcpSocketPtr &socket, const TcpMessage &msg) noexcept;
    /* get the tcp server used for listening and accepting */
    Result GetTcpServer(HccServerClientPtr &server) noexcept;
    /* get the tcp client used for outgoing connections */
    Result GetTcpClient(HccServerClientPtr &client) noexcept;

    /* added issued connecting functions */
    Result AddIssuedConnect(uint64_t tunnelId, const ExternalConnectionHandlerPtr &handler) noexcept;
    Result RemoveIssuedConnect(uint64_t tunnelId, ExternalConnectionHandlerPtr &handler) noexcept;
    Result CheckIssuedConnect(uint64_t tunnelId) noexcept;
    Result RemoveIssuedConnectAndDoCallback(uint64_t tunnelId) noexcept;

    /* added issued disconnecting functions */
    Result AddIssuedDisconnect(uint64_t tunnelId, const ExternalConnectionHandlerPtr &handler) noexcept;
    Result RemoveIssuedDisconnect(uint64_t tunnelId, ExternalConnectionHandlerPtr &handler) noexcept;
    Result CheckIssuedDisconnect(uint64_t tunnelId) noexcept;
    Result RemoveIssuedDisconnectAndDoCallback(uint64_t tunnelId) noexcept;

    /* create a tunnel for a connect request received on an accepted socket */
    Result CreateTunnelWithConnectReq(const TcpSocketPtr &socket, const TcpMessage &msg,
                                      HccTunnelPtr &outTunnel) noexcept;
    /* send a connect response with the given code to the peer */
    Result SendConnectResp(const TcpSocketPtr &socket, HccSvrConnectResp::ConnectRespCode code) noexcept;

    /* verify communicator options, new option checks should be added in this function */
    Result VerifyOptions(const HccCommunicatorOptions &options) const noexcept;

    /* select the genetty context according to the communicator options */
    Result SelectContext() noexcept;

protected:
    std::mutex mutex_;                                                   /* mutex protecting issued connects */
    HccServerClientPtr client_{nullptr};                                 /* tcp server for outgoing connections */
    HccServerClientPtr server_{nullptr};                                 /* tcp server for listening and accepting */
    std::map<uint64_t, HccTunnelPtr> tunnels_;                           /* all tunnel belong to this communicator */
    std::map<uint64_t, ExternalConnectionHandlerPtr> issuedConnects_;    /* issued connects, key is fd */
    std::map<uint64_t, ExternalConnectionHandlerPtr> issuedDisConnects_; /* issued disconnect, key is fd */
    HccContext2MemSegMap memSegMap_;                                     /* memory segment lookup map */
    std::vector<genetty_context_t> contexts_;                            /* genetty contexts of this communicator */
    ExternalServerHandler tunnelLifecycleHandler_{}; /* handler when tunnel connected or disconnected */
    HccCqeSingleHarvester cqeHarvester_;                   /* cqe harvester of the communicator */

    friend class HccServerClient;
    friend class HccServerO2OTunnel;
    friend class HccServerO2OTunnelDisconnectTimer;
    friend class HccServerO2OConnectTimer;
    friend class HccServerO2OTunnelDestroyTimer;
};

ALWAYS_INLINE Result HccServerO2OCommunicator::RegisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept
{
    (void)segment;
    (void)flags;
    return HCC_OK;
}

ALWAYS_INLINE void HccServerO2OCommunicator::UnregisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept
{
    (void)segment;
    (void)flags;
}

ALWAYS_INLINE Result HccServerO2OCommunicator::ConnectTunnel(char *url, uint32_t timeoutMs, uint32_t flags,
                                                             HccTunnelPtr &outTunnel)
{
    (void)url;
    (void)timeoutMs;
    (void)flags;
    return HCC_OK;
}

ALWAYS_INLINE void HccServerO2OCommunicator::DisconnectTunnel(HccTunnelPtr &tunnel, uint32_t flags)
{
    (void)tunnel;
    (void)flags;
}

ALWAYS_INLINE Result HccServerO2OCommunicator::GetTcpServer(HccServerClientPtr &server) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (UNLIKELY(!inited_ || server_ == nullptr)) {
        HCC_LOG_ERROR("Get tcp server failed as communicator(" << Id() << ") is not inited");
        return HCC_NOT_INITIALIZED;
    }

    server = server_;
    return HCC_OK;
}

ALWAYS_INLINE Result HccServerO2OCommunicator::GetTcpClient(HccServerClientPtr &client) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (UNLIKELY(!inited_ || client_ == nullptr)) {
        HCC_LOG_ERROR("Get tcp client failed as communicator(" << Id() << ") is not inited");
        return HCC_NOT_INITIALIZED;
    }

    client = client_;
    return HCC_OK;
}

ALWAYS_INLINE Result HccServerO2OCommunicator::CheckIssuedConnect(uint64_t tunnelId) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (issuedConnects_.find(tunnelId) == issuedConnects_.end()) {
        return HCC_NOT_FOUND;
    }

    return HCC_OK;
}

ALWAYS_INLINE Result HccServerO2OCommunicator::CheckIssuedDisconnect(uint64_t tunnelId) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (issuedDisConnects_.find(tunnelId) == issuedDisConnects_.end()) {
        return HCC_NOT_FOUND;
    }

    return HCC_OK;
}

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_SERVER_O2O_COMMUNICATOR_H
