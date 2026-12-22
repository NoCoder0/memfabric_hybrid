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
#ifndef MF_OPENDCC_HCC_SERVER_O2O_TUNNEL_H
#define MF_OPENDCC_HCC_SERVER_O2O_TUNNEL_H

#include "hcc_server_messages.h"
#include "common/genetty_socket.h"
#include "hcc_types_server.h"
#include "hcc_types_tunnel.h"

namespace ock {
namespace openDCC {
class HccServerO2OTunnel final : public HccTunnel {
public:
    explicit HccServerO2OTunnel(const HccServerO2OCommunicatorPtr &communicator) noexcept;

    Result Init(const HccTunnelOptions &options) override;
    void UnInit(uint32_t flags) override;

    Result ExportLinkInfo(uint32_t flags, hcc_tunnel_info_t *info) noexcept override;
    Result ImportLinkInfo(uint32_t flags, hcc_tunnel_info_t *info) noexcept override;
    Result BatchPost(hcc_batch_op_data_t *op_data, uint32_t batchSize, hcc_batch_op_options_t *options) override;

    HccCommunicatorPtr Communicator() const noexcept override;

    /* set/get the tunnel role, it selects the client or server transition table */
    void Role(TunnelRole role) noexcept;
    TunnelRole Role() const noexcept;

    Result Connect(const std::string &url, uint32_t timeoutMs, uint32_t flags) noexcept;
    Result ConnectAsync(const std::string &url, uint32_t timeoutMs, uint32_t flags, uint64_t ctx,
                        HccServerAsyncConnectionHandler handler) noexcept;
    Result Disconnect(uint32_t flags) noexcept;
    Result DisconnectAsync(uint32_t flags, uint64_t ctx, HccServerAsyncConnectionHandler handler) noexcept;

    /* handle the socket connected event */
    Result OnSocketConnected2Server(const TcpSocketPtr &socket) noexcept;
    Result OnMessageReceived(const TcpSocketPtr &socket, const TcpMessage &msg) noexcept;

    Result ChangeStateAndDoAction(TunnelEvent &event, const TcpMessage &msg) noexcept;

    /* bind the peer socket to the tunnel */
    void SetSocket(const TcpSocketPtr &socket) noexcept;
    int32_t GetSocketFd() const noexcept;
    Result SendMessageToPeer(const TcpMessage &message, uint32_t flags) noexcept;

private:
    /* verify tunnel options, new option checks should be added in this function */
    Result VerifyOptions(const HccTunnelOptions &options) const noexcept;

    /* prepare the handler, issue the async connection and register the issued connect */
    Result IssueAsyncConnect(const std::string &url, uint32_t timeoutMs, uint64_t ctx,
                             HccServerAsyncConnectionHandler handler) noexcept;
    /* drive the disconnect failure transition and report the result to the handler */
    Result HandleDisconnectFailure(uint64_t ctx, HccServerAsyncConnectionHandler handler, Result reason) noexcept;

    /* execute the action of one tunnel state transition */
    Result ExecuteAction(TunnelAction action, const TcpMessage &msg) noexcept;

    /* action function */
    Result ActionImport(const TcpMessage &msg) noexcept;
    Result ActionUnImport() noexcept;
    Result ActionSendConfirmMsg() noexcept;
    Result ActionCallback2User() noexcept;
    Result ActionSendDisconnectInfo() noexcept;
    Result ActionDestroyAsync() noexcept;
    Result ActionDeleteResource() noexcept;

private:
    HccServerO2OCommunicatorPtr communicator_{nullptr}; /* communicator which owns this tunnel */
    TunnelRole role_ = TUNNEL_ROLE_CLIENT;              /* role of this tunnel */
    TcpSocketPtr socket_{nullptr};                      /* peer socket */
    genetty_t genetty_{nullptr};                        /* genetty */
    HccTunnelOptions options_{};                        /* options of this tunnel */
};

ALWAYS_INLINE void HccServerO2OTunnel::Role(TunnelRole role) noexcept
{
    role_ = role;
}

ALWAYS_INLINE TunnelRole HccServerO2OTunnel::Role() const noexcept
{
    return role_;
}

ALWAYS_INLINE void HccServerO2OTunnel::SetSocket(const TcpSocketPtr &socket) noexcept
{
    socket_ = socket;
}

ALWAYS_INLINE int32_t HccServerO2OTunnel::GetSocketFd() const noexcept
{
    if (UNLIKELY(socket_ == nullptr)) {
        return -1;
    }

    return socket_->Fd();
}

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_SERVER_O2O_TUNNEL_H
