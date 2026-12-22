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
#include "hcc_server_o2o_communicator.h"

#include <arpa/inet.h>

#include "hcc_server_messages.h"
#include "hcc_server_o2o_tunnel.h"
#include "hcc_server_url.h"
#include "hcc_types_info.h"
#include "hcc_server_o2o_tunnel.h"

namespace ock {
namespace openDCC {
Result HccServerO2OCommunicator::Init(const HccCommunicatorOptions &options) noexcept
{
    /* step1: check inited_ with lock */
    std::lock_guard<std::mutex> lock(mutex_);
    if (inited_) {
        HCC_LOG_INFO("Server communicator already inited, id(" << Id() << ")");
        return HCC_OK;
    }

    /* step2: verify options */
    Result result = VerifyOptions(options);
    if (result != HCC_OK) {
        return result;
    }

    /* step3: create the accept server and the connect client */
    HccCommunicatorPtr self(this);
    server_ = mf::MakeRef<HccServerClient>(self);
    client_ = mf::MakeRef<HccServerClient>(self);
    if (server_ == nullptr || client_ == nullptr) {
        HCC_LOG_ERROR("Init communicator failed as allocate server failed, id(" << Id() << ")");
        server_ = nullptr;
        client_ = nullptr;
        return HCC_MALLOC_FAILED;
    }

    /* step4: start the accept server */
    TcpServerOptions serverOptions{};
    serverOptions.ip = options.ip;
    serverOptions.port = options.port;
    serverOptions.startListener = true;
    serverOptions.threadNamePrefix = "hcc_svr_";
    result = server_->Start(serverOptions);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Init server communicator failed as start accept server failed, ip("
                      << options.ip << "), port(" << options.port << "), result(" << result << ")");
        server_ = nullptr;
        client_ = nullptr;
        return result;
    }

    /* step5: start the connect client without listener */
    TcpServerOptions clientOptions = serverOptions;
    clientOptions.startListener = false;
    clientOptions.workerThreadCount = 2;
    clientOptions.threadNamePrefix = "hcc_clt_";
    result = client_->Start(clientOptions);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Init server communicator failed as start connect client failed, ip("
                      << options.ip << "), port(" << options.port << "), result(" << result << ")");
        server_->Stop();
        server_ = nullptr;
        client_ = nullptr;
        return result;
    }

    /* step6: start the cqe harvester */
    result = cqeHarvester_.Start(options.cqOptions, options.GetProtocol());
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Init server communicator failed as start cqe harvester failed, id(" << Id() << "), result("
                                                                                           << result << ")");
        client_->Stop();
        server_->Stop();
        server_ = nullptr;
        client_ = nullptr;
        return result;
    }

    /* step7: save options and select the genetty context */
    options_ = options;
    result = SelectContext();
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Init server communicator failed as select context failed, id(" << Id() << "), result(" << result
                                                                                      << ")");
        cqeHarvester_.Stop();
        client_->Stop();
        server_->Stop();
        server_ = nullptr;
        client_ = nullptr;
        return result;
    }

    /* step8: mark inited_ */
    inited_ = true;
    HCC_LOG_DEBUG("Server communicator inited, id(" << Id() << ")");
    return HCC_OK;
}

void HccServerO2OCommunicator::UnInit(uint32_t flags) noexcept
{
    /* step1: check init with lock */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_DEBUG("Server communicator is not inited, id(" << Id() << ")");
        return;
    }

    /* step2: do uninit inner */
    for (auto &it : tunnels_) {
        auto *tunnel = static_cast<HccTunnel *>(it.second.Get());
        if (tunnel != nullptr) {
            tunnel->UnInit(flags);
        }
    }
    tunnels_.clear();
    issuedConnects_.clear();
    issuedDisConnects_.clear();
    for (auto context : contexts_) {
        if (context != nullptr) {
            genetty_context_return(context, 0);
        }
    }
    contexts_.clear();
    cqeHarvester_.Stop();
    if (client_ != nullptr) {
        client_->Stop();
        client_ = nullptr;
    }
    if (server_ != nullptr) {
        server_->Stop();
        server_ = nullptr;
    }

    /* step3: mark inited_ */
    inited_ = false;
    HCC_LOG_DEBUG("Server communicator uninited, id(" << Id() << ")");
}

Result HccServerO2OCommunicator::SelectContext() noexcept
{
    /* step1: get the genetty type from the communicator options */
    genetty_type_t type = options_.GetProtocol();
    if (UNLIKELY(type == GEN_TYPE_INVALID)) {
        HCC_LOG_ERROR("Select context failed as protocol(" << options_.protocol << ") is invalid, id(" << Id() << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step2: get the context by communicator options */
    const HccCqOptions &options = options_.cqOptions;
    genetty_context_t context = nullptr;
    if (!options.ipMask.empty()) {
        context = genetty_context_get_by_ip(type, options.ipMask.c_str(), 0);
    } else if (options.deviceIndex != UINT16_MAX) {
        context = genetty_context_get_by_id(type, options.deviceIndex, 0);
    }

    if (UNLIKELY(context == nullptr)) {
        HCC_LOG_ERROR("Select context failed as get context failed, type(" << type << "), ip mask(" << options.ipMask
                                                                           << "), device index(" << options.deviceIndex
                                                                           << "), id(" << Id() << ")");
        return HCC_DEVICE_ERROR;
    }

    /* step3: save the selected context */
    contexts_.push_back(context);
    HCC_LOG_DEBUG("Select context finished, type(" << type << "), ip mask(" << options.ipMask << "), device index("
                                                   << options.deviceIndex << "), context count(" << contexts_.size()
                                                   << "), id(" << Id() << ")");
    return HCC_OK;
}

Result HccServerO2OCommunicator::CreateTunnel(hcc_tunnel_options_t *options, HccTunnelPtr &tunnel)
{
    /* step1: check param */
    (void)options;

    /* step2: check init with lock */
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!inited_) {
            HCC_LOG_ERROR("Create tunnel failed as communicator(" << Id() << ") is not inited");
            return HCC_NOT_INITIALIZED;
        }
    }

    /* step3: create tunnel without lock, inject the communicator */
    HccServerO2OCommunicatorPtr self(this);
    auto newTunnel = mf::MakeRef<HccServerO2OTunnel>(self);
    if (newTunnel == nullptr) {
        HCC_LOG_ERROR("Create tunnel failed as allocate tunnel failed, communicator(" << Id() << ")");
        return HCC_MALLOC_FAILED;
    }
    HccTunnelPtr tmpTunnel = newTunnel.Get();

    /* step4: init tunnel without lock */
    HccTunnelOptions tunnelOptions{};
    tunnelOptions.post_wr_for_write_imm = options_.cqOptions.postWrForWriteImm;
    tunnelOptions.tunnel_service_level = options_.tunnelServiceLevel;
    tunnelOptions.tunnel_sq_depth = options_.tunnelSqDepth;
    tunnelOptions.tunnel_rq_depth = options_.cqOptions.tunnelRqDepth;
    tunnelOptions.tunnel_timeout_factor = options_.tunnelTimeoutFactor;
    tunnelOptions.links_count_per_tunnel = options_.linksCountPerTunnel;
    tunnelOptions.flags = options_.flags;
    Result result = tmpTunnel->Init(tunnelOptions);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Create tunnel(" << tmpTunnel->Id() << ") failed as init failed, result(" << result << ")");
        return result;
    }

    /* step5: add tunnel into map with lock */
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!inited_) {
            HCC_LOG_ERROR("Create tunnel failed as communicator(" << Id() << ") is not inited");
            return HCC_NOT_INITIALIZED;
        }
        if (tunnels_.find(tmpTunnel->Id()) != tunnels_.end()) {
            HCC_LOG_ERROR("Create tunnel(" << tmpTunnel->Id() << ") failed as tunnel already exists");
            return HCC_ERROR;
        }
        tunnels_[tmpTunnel->Id()] = tmpTunnel;
    }

    tunnel = tmpTunnel;
    HCC_LOG_DEBUG("Create tunnel successfully, id(" << Id() << "), tunnel id(" << tmpTunnel->Id() << ")");
    return HCC_OK;
}

Result HccServerO2OCommunicator::LookupTunnel(hcc_tunnel_t tunnel, HccTunnelPtr &out) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(tunnel != nullptr, "Lookup tunnel failed as tunnel handle is null", HCC_INVALID_PARAM);
    auto *rawTunnel = static_cast<HccTunnel *>(tunnel);

    /* step2: check init with lock */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_ERROR("Lookup tunnel failed as communicator(" << Id() << ") is not inited");
        return HCC_NOT_INITIALIZED;
    }

    /* step5: find tunnel from map with lock */
    auto it = tunnels_.find(rawTunnel->Id());
    if (it == tunnels_.end() || it->second.Get() != rawTunnel) {
        HCC_LOG_ERROR("Lookup tunnel(" << rawTunnel->Id() << ") failed as tunnel not found");
        return HCC_NOT_FOUND;
    }

    out = it->second;
    return HCC_OK;
}

void HccServerO2OCommunicator::DestroyTunnel(hcc_tunnel_t tunnel, uint32_t flags) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_NO_RETURN(tunnel != nullptr, "Destroy tunnel failed as tunnel handle is null");
    auto *rawTunnel = static_cast<HccTunnel *>(tunnel);

    /* step2: check init with lock */
    HccTunnelPtr tmpTunnel;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!inited_) {
            HCC_LOG_ERROR("Destroy tunnel failed as communicator(" << Id() << ") is not inited");
            return;
        }

        /* step3: find tunnel with lock and assign to tmp */
        auto it = tunnels_.find(rawTunnel->Id());
        if (it == tunnels_.end() || it->second.Get() != rawTunnel) {
            HCC_LOG_ERROR("Destroy tunnel(" << rawTunnel->Id() << ") failed as tunnel not found");
            return;
        }
        tmpTunnel = it->second;
        tunnels_.erase(it);
    }

    /* step4: uninit tunnel without lock */
    tmpTunnel->UnInit(flags);
    HCC_LOG_DEBUG("Destroy tunnel successfully, id(" << Id() << "), tunnel id(" << tmpTunnel->Id() << ")");
}

Result HccServerO2OCommunicator::RegisterTunnelHandler(uint32_t flags, uint64_t ctx, HccServerTunnelHandler handler)
{
    (void)flags;

    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(handler != nullptr, "Register tunnel handler failed as handler is null", HCC_INVALID_PARAM);

    /* step2: store the handler and user context with lock */
    std::lock_guard<std::mutex> lock(mutex_);
    if (tunnelLifecycleHandler_.tunnelLifecycleHandler_ != nullptr) {
        HCC_LOG_INFO("Register tunnel handler replaces the existing handler, communicator(" << Id() << ")");
    }
    tunnelLifecycleHandler_.tunnelLifecycleHandler_ = handler;
    tunnelLifecycleHandler_.usrCtx = ctx;

    HCC_LOG_DEBUG("Register tunnel handler successfully, communicator(" << Id() << ")");
    return HCC_OK;
}

Result HccServerO2OCommunicator::ConnectTunnelAsync(const std::string &url, uint32_t timeoutMs, uint32_t flags,
                                                    uint64_t ctx, HccServerAsyncConnectionHandler handler,
                                                    HccTunnelPtr &outTunnel)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(!url.empty(), "Connect tunnel async failed as url is empty", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(handler != nullptr, "Connect tunnel async failed as handler is null", HCC_INVALID_PARAM);

    /* step2: create a tunnel */
    HccTunnelPtr tunnel;
    Result result = CreateTunnel(nullptr, tunnel);
    if (UNLIKELY(result != HCC_OK || tunnel == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel async failed as create tunnel failed, url(" << url << "), result(" << result
                                                                                  << ")");
        return result != HCC_OK ? result : HCC_ERROR;
    }

    /* step3: dispatch the connection to the tunnel */
    auto concreteTunnel = mf::RefStaticCastToRaw<HccServerO2OTunnel, HccTunnel>(tunnel.Get());
    concreteTunnel->Role(TUNNEL_ROLE_CLIENT);
    result = concreteTunnel->ConnectAsync(url, timeoutMs, flags, ctx, handler);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Connect tunnel async failed as connect failed, tunnel id(" << tunnel->Id() << "), url(" << url
                                                                                  << "), result(" << result << ")");
        return result;
    }

    outTunnel = tunnel;
    return HCC_OK;
}

Result HccServerO2OCommunicator::DisconnectTunnelAsync(HccTunnelPtr &tunnel, uint32_t flags, uint64_t ctx,
                                                       HccServerAsyncConnectionHandler handler)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(tunnel != nullptr, "Disconnect tunnel async failed as tunnel is null", HCC_INVALID_PARAM);

    /* step2: check if tunnel in tunnels_ with lock */
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (auto it = tunnels_.find(tunnel->Id()); UNLIKELY(it == tunnels_.end() || it->second.Get() != tunnel.Get())) {
            HCC_LOG_ERROR("Disconnect tunnel async failed as tunnel not found, tunnel id(" << tunnel->Id() << ")");
            return HCC_NOT_FOUND;
        }
    }

    /* step3: dispatch the disconnection to the tunnel */
    auto concreteTunnel = mf::RefStaticCastToRaw<HccServerO2OTunnel, HccTunnel>(tunnel.Get());
    if (UNLIKELY(concreteTunnel == nullptr)) {
        HCC_LOG_ERROR("Disconnect tunnel async failed as tunnel type is invalid, tunnel id(" << tunnel->Id() << ")");
        return HCC_INVALID_PARAM;
    }

    return concreteTunnel->DisconnectAsync(flags, ctx, handler);
}

Result HccServerO2OCommunicator::OnClientConnected2Server(const TcpSocketPtr &socket) noexcept
{
    /* step1: check socket */
    HCC_ASSERT_MSG_RETURN(socket != nullptr, "Handle client connected failed as socket is null", HCC_INVALID_PARAM);

    /* step2: find the tunnel by the tunnel id bound to the socket */
    uint64_t tunnelId = socket->UpCtx1();
    HccTunnelPtr tunnel;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (auto it = tunnels_.find(tunnelId); it != tunnels_.end()) {
            tunnel = it->second;
        }
    }
    if (UNLIKELY(tunnel == nullptr)) {
        HCC_LOG_ERROR("Handle client connected failed as tunnel not found, tunnel id(" << tunnelId << "), fd("
                                                                                       << socket->Fd() << ")");
        return HCC_NOT_FOUND;
    }

    /* step3: dispatch the socket connected event to the tunnel */
    auto concreteTunnel = mf::RefStaticCastToRaw<HccServerO2OTunnel, HccTunnel>(tunnel.Get());
    if (UNLIKELY(concreteTunnel == nullptr)) {
        HCC_LOG_ERROR("Handle client connected failed as tunnel type is invalid, tunnel id(" << tunnelId << ")");
        return HCC_ERROR;
    }

    return concreteTunnel->OnSocketConnected2Server(socket);
}

Result HccServerO2OCommunicator::OnPeerMessage(const TcpSocketPtr &socket, const TcpMessage &msg) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(socket != nullptr, "Handle peer message failed as socket is null", HCC_INVALID_PARAM);
    HCC_LOG_DEBUG("Handle peer message, conn(" << socket->GetConnString() << ")");

    /* step2: if socket is not client and msg opCode == HS_OP_CONNECT_REQ, create HccServerO2OTunnel */
    HccTunnelPtr tunnel;
    if (!socket->IsClient() && msg.opcode == HS_OP_CONNECT_REQ) {
        Result result = CreateTunnelWithConnectReq(socket, msg, tunnel);
        if (UNLIKELY(result != HCC_OK)) {
            HCC_LOG_ERROR("Handle peer message failed as create tunnel failed, conn(" << socket->GetConnString()
                                                                                      << "), result(" << result << ")");
            return result;
        }
    }

    /* step3: get socket id and get tunnel from tunnels_ */
    uint64_t tunnelId = socket->UpCtx1();
    if (tunnel == nullptr) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = tunnels_.find(tunnelId);
        if (it != tunnels_.end()) {
            tunnel = it->second;
        }
    }
    if (UNLIKELY(tunnel == nullptr)) {
        HCC_LOG_ERROR("Handle peer message failed as tunnel not found, tunnel id("
                      << tunnelId << "), conn(" << socket->GetConnString() << "), fd(" << socket->Fd() << ")");
        return HCC_NOT_FOUND;
    }

    /* step4: call concrete tunnel */
    auto *concreteTunnel = mf::RefStaticCastToRaw<HccServerO2OTunnel, HccTunnel>(tunnel.Get());
    return concreteTunnel->OnMessageReceived(socket, msg);
}

Result HccServerO2OCommunicator::CreateTunnelWithConnectReq(const TcpSocketPtr &socket, const TcpMessage &msg,
                                                            HccTunnelPtr &outTunnel) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(socket != nullptr, "Create tunnel with connect request failed as socket is null",
                          HCC_INVALID_PARAM);

    /* step2: create the tunnel to a temporary object */
    HccTunnelPtr tmpTunnel;
    Result result = CreateTunnel(nullptr, tmpTunnel);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Create tunnel with connect request failed as create tunnel failed, conn("
                      << socket->GetConnString() << "), opcode(" << static_cast<HccSvrReqOp>(msg.opcode) << "), result("
                      << result << ")");
        (void)SendConnectResp(socket, HccSvrConnectResp::RC_TUNNEL_CREATE_FAILED);
        return result;
    }

    /* step3: bind the socket and mark the tunnel as tcp connected */
    auto *concreteTunnel = mf::RefStaticCastToRaw<HccServerO2OTunnel, HccTunnel>(tmpTunnel.Get());
    concreteTunnel->Role(TUNNEL_ROLE_SERVER);
    concreteTunnel->SetSocket(socket);
    (void)concreteTunnel->Stage(TUNNEL_INFO_RECEIVED);
    socket->UpCtx1(tmpTunnel->Id());

    /* step4: add the tunnel into tunnels_ */
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tunnels_[tmpTunnel->Id()] = tmpTunnel;
    }

    /* step5: assign the created tunnel to the output parameter last */
    outTunnel = tmpTunnel;

    HCC_LOG_DEBUG("Create tunnel with connect request successfully, conn("
                  << socket->GetConnString() << "), opcode(" << static_cast<HccSvrReqOp>(msg.opcode) << "), tunnel id("
                  << outTunnel->Id() << ")");
    return HCC_OK;
}

Result HccServerO2OCommunicator::SendConnectResp(const TcpSocketPtr &socket,
                                                 HccSvrConnectResp::ConnectRespCode code) noexcept
{
    HCC_ASSERT_MSG_RETURN(socket != nullptr, "Send connect response failed as socket is null", HCC_INVALID_PARAM);

    TcpMessage message;
    message.opcode = HS_OP_CONNECT_RESP;
    message.result = static_cast<int16_t>(code);

    Result result = socket->BlockSend(message);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_WARN("Send connect response failed, conn(" << socket->GetConnString() << "), code(" << code << "), fd("
                                                           << socket->Fd() << "), result(" << result << ")");
        return result;
    }

    return HCC_OK;
}

Result HccServerO2OCommunicator::AddIssuedConnect(uint64_t tunnelId,
                                                  const ExternalConnectionHandlerPtr &handler) noexcept
{
    HCC_ASSERT_MSG_RETURN(handler != nullptr, "Add issued connect failed as handler is null", HCC_INVALID_PARAM);

    std::lock_guard<std::mutex> lock(mutex_);
    if (issuedConnects_.find(tunnelId) != issuedConnects_.end()) {
        HCC_LOG_INFO("Add issued connect(" << tunnelId << ") failed as already exists");
        return HCC_OK;
    }

    issuedConnects_[tunnelId] = handler;
    return HCC_OK;
}

Result HccServerO2OCommunicator::RemoveIssuedConnect(uint64_t tunnelId, ExternalConnectionHandlerPtr &handler) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = issuedConnects_.find(tunnelId);
    if (it == issuedConnects_.end()) {
        HCC_LOG_DEBUG("Remove issued connect(" << tunnelId << ") failed as not found");
        return HCC_NOT_FOUND;
    }

    handler = it->second;
    issuedConnects_.erase(it);
    return HCC_OK;
}

Result HccServerO2OCommunicator::RemoveIssuedConnectAndDoCallback(uint64_t tunnelId) noexcept
{
    ExternalConnectionHandlerPtr handler;
    Result result = RemoveIssuedConnect(tunnelId, handler);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_INFO("Remove issued connect and do callback failed as remove failed, tunnel id("
                     << tunnelId << "), result(" << result << ")");
        return result;
    }

    if (handler != nullptr && handler->handler != nullptr) {
        handler->handler(handler->tunnel.Get(), handler->usrCtx, HCC_OK);
    }
    return HCC_OK;
}

Result HccServerO2OCommunicator::AddIssuedDisconnect(uint64_t tunnelId,
                                                     const ExternalConnectionHandlerPtr &handler) noexcept
{
    HCC_ASSERT_MSG_RETURN(handler != nullptr, "Add issued disconnect failed as handler is null", HCC_INVALID_PARAM);

    std::lock_guard<std::mutex> lock(mutex_);
    if (issuedDisConnects_.find(tunnelId) != issuedDisConnects_.end()) {
        HCC_LOG_INFO("Add issued disconnect(" << tunnelId << ") failed as already exists");
        return HCC_OK;
    }

    issuedDisConnects_[tunnelId] = handler;
    return HCC_OK;
}

Result HccServerO2OCommunicator::RemoveIssuedDisconnect(uint64_t tunnelId,
                                                        ExternalConnectionHandlerPtr &handler) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = issuedDisConnects_.find(tunnelId);
    if (it == issuedDisConnects_.end()) {
        HCC_LOG_DEBUG("Remove issued disconnect(" << tunnelId << ") failed as not found");
        return HCC_NOT_FOUND;
    }

    handler = it->second;
    issuedDisConnects_.erase(it);
    return HCC_OK;
}

Result HccServerO2OCommunicator::RemoveIssuedDisconnectAndDoCallback(uint64_t tunnelId) noexcept
{
    ExternalConnectionHandlerPtr handler;
    Result result = RemoveIssuedDisconnect(tunnelId, handler);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_INFO("Remove issued disconnect and do callback failed as remove failed, tunnel id("
                     << tunnelId << "), result(" << result << ")");
        return result;
    }

    if (handler != nullptr && handler->handler != nullptr) {
        handler->handler(handler->tunnel.Get(), handler->usrCtx, HCC_OK);
    }
    return HCC_OK;
}

Result HccServerO2OCommunicator::VerifyOptions(const HccCommunicatorOptions &options) const noexcept
{
    const HccCqOptions &cq = options.cqOptions;
    constexpr size_t MAX_IP_MASK_LEN = 255;
    constexpr uint32_t MAX_SERVICE_LEVEL = 255;
    constexpr uint16_t MAX_TIMEOUT_FACTOR = 31;
    struct in_addr ipAddr{};

    /* step0: verify protocol and vendor */
    HCC_ASSERT_MSG_RETURN(options.VerifyProtocol(),
                          "Verify options failed as protocol(" << options.protocol << ") is invalid, id(" << Id()
                                                               << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.VerifyVendor(),
                          "Verify options failed as vendor(" << options.GetVendor() << ") is empty, id(" << Id() << ")",
                          HCC_INVALID_PARAM);

    /* step1: verify server options */
    HCC_ASSERT_MSG_RETURN(inet_pton(AF_INET, options.ip.c_str(), &ipAddr) == 1,
                          "Verify options failed as ip(" << options.ip << ") is invalid, id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.port != 0, "Verify options failed as port is 0, id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(!options.autoFindPort || options.endPort > options.port,
                          "Verify options failed as end port(" << options.endPort << ") <= port(" << options.port
                                                               << "), id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(!(options.dontListen && options.autoFindPort),
                          "Verify options failed as dontListen and autoFindPort are both true, id(" << Id() << ")",
                          HCC_INVALID_PARAM);

    /* step2: verify cq options */
    HCC_ASSERT_MSG_RETURN(cq.mode == TM_ONE_2_ONE || cq.mode == TM_MANY_2_MANY,
                          "Verify options failed as mode(" << cq.mode << ") is invalid, id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(cq.ipMask.size() <= MAX_IP_MASK_LEN,
                          "Verify options failed as ip mask length(" << cq.ipMask.size() << ") is out of range, id("
                                                                     << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(cq.deviceIndex != UINT16_MAX,
                          "Verify options failed as device index(" << cq.deviceIndex << ") is invalid, id(" << Id()
                                                                   << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(cq.cqCountPerDevice != 0,
                          "Verify options failed as cq count per device is 0, id(" << Id() << ")", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(cq.cqDepth != 0, "Verify options failed as cq depth is 0, id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(cq.tunnelRqDepth != 0, "Verify options failed as tunnel rq depth is 0, id(" << Id() << ")",
                          HCC_INVALID_PARAM);

    /* step3: verify common options */
    HCC_ASSERT_MSG_RETURN(options.tunnelServiceLevel <= MAX_SERVICE_LEVEL,
                          "Verify options failed as tunnel service level(" << options.tunnelServiceLevel
                                                                           << ") is out of range, id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.tunnelSqDepth != 0,
                          "Verify options failed as tunnel sq depth is 0, id(" << Id() << ")", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.tunnelTimeoutFactor <= MAX_TIMEOUT_FACTOR,
                          "Verify options failed as tunnel timeout factor(" << options.tunnelTimeoutFactor
                                                                            << ") is out of range, id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.linksCountPerTunnel != 0,
                          "Verify options failed as links count per tunnel is 0, id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.flags == 0,
                          "Verify options failed as flags(" << options.flags << ") is not 0, id(" << Id() << ")",
                          HCC_INVALID_PARAM);

    return HCC_OK;
}
} // namespace openDCC
} // namespace ock
