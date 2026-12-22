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
 * @file hcc_server_o2o_tunnel.cpp
 * @brief Implementation of the internal one-to-one tunnel used by the HCC server.
 */

#include "hcc_server_o2o_tunnel.h"

#include "hcc_server_o2o_communicator.h"
#include "hcc_server_destory_timer.h"
#include "common/genetty_socket.h"
#include "hcc_types_info.h"
#include "hcc_server_url.h"

namespace ock {
namespace openDCC {
HccServerO2OTunnel::HccServerO2OTunnel(const HccServerO2OCommunicatorPtr &communicator) noexcept
    : communicator_(communicator)
{}

HccCommunicatorPtr HccServerO2OTunnel::Communicator() const noexcept
{
    return HccCommunicatorPtr(communicator_.Get());
}

Result HccServerO2OTunnel::VerifyOptions(const HccTunnelOptions &options) const noexcept
{
    constexpr uint32_t MAX_SERVICE_LEVEL = 255;
    constexpr uint16_t MAX_TIMEOUT_FACTOR = 31;

    HCC_ASSERT_MSG_RETURN(options.tunnel_sq_depth != 0,
                          "Verify tunnel options failed as sq depth is 0, tunnel id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.tunnel_rq_depth != 0,
                          "Verify tunnel options failed as rq depth is 0, tunnel id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.tunnel_service_level <= MAX_SERVICE_LEVEL,
                          "Verify tunnel options failed as service level(" << options.tunnel_service_level
                                                                           << ") is out of range, tunnel id("
                                                                           << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.tunnel_timeout_factor <= MAX_TIMEOUT_FACTOR,
                          "Verify tunnel options failed as timeout factor(" << options.tunnel_timeout_factor
                                                                            << ") is out of range, tunnel id("
                                                                            << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.links_count_per_tunnel != 0,
                          "Verify tunnel options failed as links count is 0, tunnel id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options.flags == 0,
                          "Verify tunnel options failed as flags(" << options.flags << ") is not 0, tunnel id("
                                                                    << Id() << ")",
                          HCC_INVALID_PARAM);
    return HCC_OK;
}

Result HccServerO2OTunnel::Init(const HccTunnelOptions &options)
{
    /* step1: verify options by calling VerifyOptions */
    Result result = VerifyOptions(options);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Init tunnel(" << Id() << ") failed as verify options failed, result(" << result << ")");
        return result;
    }

    /* step2: set options */
    options_ = options;

    /* step3: get first context from communicator */
    if (UNLIKELY(communicator_ == nullptr || communicator_->contexts_.empty())) {
        HCC_LOG_ERROR("Init tunnel(" << Id() << ") failed as communicator context is empty");
        return HCC_NOT_INITIALIZED;
    }
    genetty_context_t context = communicator_->contexts_.front();
    if (UNLIKELY(context == nullptr)) {
        HCC_LOG_ERROR("Init tunnel(" << Id() << ") failed as communicator context is null");
        return HCC_NOT_INITIALIZED;
    }
    genetty_cq_t cq = communicator_->cqeHarvester_.GetCq();
    if (UNLIKELY(cq == nullptr)) {
        HCC_LOG_ERROR("Init tunnel(" << Id() << ") failed as communicator cq is null, context(" << context << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step4: create genetty_t */
    genetty_options_t genettyOptions{};
    genetty_options_init(&genettyOptions);
    genettyOptions.cq_handle = cq;
    genettyOptions.sq_depth = options_.tunnel_sq_depth;
    genettyOptions.rq_depth = options_.tunnel_rq_depth;
    genettyOptions.flags = options_.flags;
    genettyOptions.service_level = options_.tunnel_service_level;
    genettyOptions.timeout_factor = options_.tunnel_timeout_factor;
    genetty_ = genetty_create(&genettyOptions);
    if (UNLIKELY(genetty_ == nullptr)) {
        HCC_LOG_ERROR("Init tunnel(" << Id() << ") failed as create genetty failed, sq depth("
                                     << options_.tunnel_sq_depth << "), rq depth(" << options_.tunnel_rq_depth
                                     << "), service level(" << options_.tunnel_service_level << "), timeout factor("
                                     << options_.tunnel_timeout_factor << ")");
        return HCC_ERROR;
    }

    /* step5: set stage */
    (void)Stage(TUNNEL_INITED);
    HCC_LOG_DEBUG("Init tunnel(" << Id() << ") successfully, context(" << context << "), cq(" << cq << ")");
    return HCC_OK;
}

void HccServerO2OTunnel::UnInit(uint32_t flags)
{
    /* step1: set state to async destroy */
    TunnelStage previous = Stage(TUNNEL_DESTROYING);
    bool first = (previous != TUNNEL_DESTROYING && previous != TUNNEL_FINISHED);

    /* release the local genetty and socket resources before the async timer fires */
    if (genetty_ != nullptr) {
        genetty_destroy(genetty_, flags);
        genetty_ = nullptr;
    }
    if (socket_ != nullptr) {
        socket_->Disconnect();
        socket_ = nullptr;
    }
    if (!first) {
        HCC_LOG_DEBUG("Uninit tunnel skipped timer as stage(" << previous << ") is already destroying, tunnel id("
                                                               << Id() << ")");
        return;
    }

    /* step2: create timer to destroy async */
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_ERROR("Uninit tunnel failed as communicator is null, tunnel id(" << Id() << ")");
        return;
    }
    auto destroyTimer = mf::MakeRef<HccServerO2OTunnelDestroyTimer>(communicator_, this, TUNNEL_DESTROY_DELAY_MS);
    if (UNLIKELY(destroyTimer == nullptr)) {
        HCC_LOG_ERROR("Uninit tunnel failed as allocate destroy timer failed, tunnel id(" << Id() << ")");
        return;
    }
    TimerEntryPtr timer = destroyTimer.Get();
    if (UNLIKELY(!TimerManager::Instance().Enqueue(timer))) {
        HCC_LOG_ERROR("Uninit tunnel failed as enqueue destroy timer failed, tunnel id(" << Id() << ")");
        return;
    }
    HCC_LOG_DEBUG("Uninit tunnel scheduled async destroy, tunnel id(" << Id() << ")");
}

Result HccServerO2OTunnel::ExportLinkInfo(uint32_t flags, hcc_tunnel_info_t *info) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(info != nullptr, "Export link info failed as info is null, tunnel id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    info->data = nullptr;
    info->length = 0;

    /* step2: check stage */
    TunnelStage stage = Stage();
    if (UNLIKELY(stage == TUNNEL_UNKNOWN || stage >= TUNNEL_DISCONNECTING)) {
        HCC_LOG_ERROR("Export link info failed as stage(" << stage << ") is invalid, tunnel id(" << Id() << ")");
        return HCC_ERROR;
    }
    if (UNLIKELY(genetty_ == nullptr || communicator_ == nullptr)) {
        HCC_LOG_ERROR("Export link info failed as genetty(" << genetty_ << ") or communicator is null, tunnel id("
                                                            << Id() << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step3: export genetty info */
    hcc_link_info_t linkInfo{};
    int32_t ret = genetty_export(genetty_, flags, &linkInfo);
    if (UNLIKELY(ret != GEN_OK)) {
        HCC_LOG_ERROR("Export link info failed as genetty export failed, tunnel id(" << Id() << "), result(" << ret
                                                                                      << ")");
        return ret;
    }

    /* step4: build tunnel info and set out param */
    HccTunnelInfo tunnelInfo(communicator_->Id(), INVALID_ID, Id(),
                             static_cast<uint8_t>(communicator_->options_.GetProtocol()),
                             communicator_->Mode() == TM_MANY_2_MANY ? 1 : 0, static_cast<int32_t>(getpid()),
                             communicator_->options_.ip);
    if (UNLIKELY(!tunnelInfo.AddLinkInfo(linkInfo))) {
        HCC_LOG_ERROR("Export link info failed as add link info failed, tunnel id(" << Id() << "), length("
                                                                                   << linkInfo.length << ")");
        genetty_link_info_free(&linkInfo);
        return HCC_ERROR;
    }
    genetty_link_info_free(&linkInfo);

    Result result = tunnelInfo.Export(info, flags);
    if (UNLIKELY(result != GEN_OK)) {
        HCC_LOG_ERROR("Export link info failed as export tunnel info failed, tunnel id(" << Id() << "), result("
                                                                                         << result << ")");
        return result;
    }
    return HCC_OK;
}

Result HccServerO2OTunnel::ImportLinkInfo(uint32_t flags, hcc_tunnel_info_t *info) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(info != nullptr, "Import link info failed as info is null, tunnel id(" << Id() << ")",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(info->data != nullptr && info->length != 0,
                          "Import link info failed as info data(" << info->data << ") or length(" << info->length
                                                                   << ") is invalid, tunnel id(" << Id() << ")",
                          HCC_INVALID_PARAM);

    /* step2: check stage */
    TunnelStage stage = Stage();
    if (UNLIKELY(stage == TUNNEL_UNKNOWN || stage >= TUNNEL_DISCONNECTING)) {
        HCC_LOG_ERROR("Import link info failed as stage(" << stage << ") is invalid, tunnel id(" << Id() << ")");
        return HCC_ERROR;
    }
    if (UNLIKELY(genetty_ == nullptr)) {
        HCC_LOG_ERROR("Import link info failed as genetty is null, tunnel id(" << Id() << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step3: deserialize info */
    HccTunnelInfo tunnelInfo;
    Result result = tunnelInfo.Import(info, flags);
    if (UNLIKELY(result != GEN_OK)) {
        HCC_LOG_ERROR("Import link info failed as deserialize tunnel info failed, tunnel id("
                      << Id() << "), length(" << info->length << "), result(" << result << ")");
        return result;
    }

    /* step4: call genetty api to import */
    auto &links = tunnelInfo.Links();
    if (UNLIKELY(links.size() != 1)) {
        HCC_LOG_ERROR("Import link info failed as link count(" << links.size() << ") is not supported, tunnel id("
                                                               << Id() << ")");
        return HCC_INVALID_PARAM;
    }
    int32_t ret = genetty_import(genetty_, &links.front(), flags);
    if (UNLIKELY(ret != GEN_OK)) {
        HCC_LOG_ERROR("Import link info failed as genetty import failed, tunnel id("
                      << Id() << "), link length(" << links.front().length << "), result(" << ret << ")");
        return ret;
    }
    return HCC_OK;
}

Result HccServerO2OTunnel::BatchPost(hcc_batch_op_data_t *op_data, uint32_t batchSize,
                                     hcc_batch_op_options_t *options)
{
    /* step1: check stage */
    if (UNLIKELY(Stage() != TUNNEL_ESTABLISHED)) {
        HCC_LOG_ERROR("Batch post failed as stage(" << Stage() << ") is invalid, tunnel id(" << Id() << ")");
        return HCC_ERROR;
    }

    /* step2: call genetty to do batch post */
    if (UNLIKELY(genetty_ == nullptr)) {
        HCC_LOG_ERROR("Batch post failed as genetty is null, tunnel id(" << Id() << "), batch size(" << batchSize
                                                                        << ")");
        return HCC_NOT_INITIALIZED;
    }
    int32_t ret = genetty_batch_post(genetty_, op_data, batchSize, options);
    if (UNLIKELY(ret != GEN_OK)) {
        HCC_LOG_ERROR("Batch post failed as genetty batch post failed, tunnel id(" << Id() << "), batch size("
                                                                                   << batchSize << "), result(" << ret
                                                                                   << ")");
        return ret;
    }
    return HCC_OK;
}
Result HccServerO2OTunnel::Connect(const std::string &url, uint32_t timeoutMs, uint32_t flags) noexcept
{
    (void)url;
    (void)timeoutMs;
    (void)flags;
    return HCC_OK;
}

Result HccServerO2OTunnel::ConnectAsync(const std::string &url, uint32_t timeoutMs, uint32_t flags, uint64_t ctx,
                                        HccServerAsyncConnectionHandler handler) noexcept
{
    (void)flags;

    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(!url.empty(), "Connect tunnel async failed as url is empty", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(handler != nullptr, "Connect tunnel async failed as handler is null", HCC_INVALID_PARAM);

    /* step2: check tunnel stage */
    if (UNLIKELY(Stage() != TUNNEL_INITED)) {
        HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as stage(" << Stage() << ") is invalid");
        return HCC_ERROR;
    }

    auto connectTimer = mf::MakeRef<HccServerO2OConnectTimer>(communicator_, this, timeoutMs);
    if (UNLIKELY(connectTimer == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as allocate connect timer failed");
        return HCC_MALLOC_FAILED;
    }

    /* step3: prepare the handler and issue the connection */
    Result result = IssueAsyncConnect(url, timeoutMs, ctx, handler);
    if (LIKELY(result == HCC_OK)) {
        TimerEntryPtr timer = connectTimer.Get();
        if (UNLIKELY(!TimerManager::Instance().Enqueue(timer))) {
            HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as enqueue connect timer failed");
            return HCC_ERROR;
        }

        return HCC_OK;
    }

    /* step5: issue failed, drive the state machine to clean up */
    HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as issue async connect failed, result(" << result
                                    << ")");
    TunnelEvent event = TCP_INFO_MSG_SENT_FAILED;
    Result actionResult = ChangeStateAndDoAction(event, TcpMessage::Dummy);
    if (UNLIKELY(actionResult != HCC_OK)) {
        HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as change state with action failed, result("
                                        << actionResult << ")");
    }

    return result;
}

Result HccServerO2OTunnel::IssueAsyncConnect(const std::string &url, uint32_t timeoutMs, uint64_t ctx,
                                             HccServerAsyncConnectionHandler handler) noexcept
{
    /* step1: parse the url */
    HccServerUrl parsedUrl(url);
    Result result = parsedUrl.Deserialize();
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as parse url failed, url(" << url << "), result("
                                        << result << ")");
        return result;
    }

    /* step2: allocate the external connection handler */
    auto extHandler = mf::MakeRef<ExternalConnectionHandler>();
    if (UNLIKELY(extHandler == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as allocate handler failed");
        return HCC_MALLOC_FAILED;
    }
    extHandler->handler = handler;
    extHandler->usrCtx = ctx;
    extHandler->tunnel = HccTunnelPtr(this);
    extHandler->ip = parsedUrl.GetIp();
    extHandler->port = parsedUrl.GetPort();
    extHandler->timeoutMs = timeoutMs;

    /* step3: get the tcp server from the communicator */
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_ERROR("Connect tunnel(" << Id() << ") async failed as communicator is invalid");
        return HCC_NOT_INITIALIZED;
    }
    HccServerClientPtr client;
    result = communicator_->GetTcpClient(client);
    if (UNLIKELY(result != HCC_OK)) {
        return result;
    }

    /* step4: register the issued connect before issuing the connection */
    uint64_t tunnelId = Id();
    result = communicator_->AddIssuedConnect(tunnelId, extHandler);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Connect tunnel(" << tunnelId << ") async failed as add issued connect failed, result(" << result
                                        << ")");
        return result;
    }

    /* step5: issue the async connection, roll back the issued connect when it fails */
    result = client->ConnectAsync(extHandler->ip, extHandler->port, tunnelId);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Connect tunnel(" << tunnelId << ") async failed as connect failed, ip(" << extHandler->ip
                                        << "), port(" << extHandler->port << "), result(" << result << ")");
        (void)communicator_->RemoveIssuedConnect(tunnelId, extHandler);
        return result;
    }

    return HCC_OK;
}

Result HccServerO2OTunnel::Disconnect(uint32_t flags) noexcept
{
    (void)flags;
    return HCC_OK;
}

Result HccServerO2OTunnel::DisconnectAsync(uint32_t flags, uint64_t ctx,
                                           HccServerAsyncConnectionHandler handler) noexcept
{
    (void)flags;

    /* step1: check the tunnel stage */
    if (UNLIKELY(Stage() != TUNNEL_ESTABLISHED)) {
        HCC_LOG_ERROR("Disconnect tunnel(" << Id() << ") async failed as stage(" << Stage() << ") is invalid");
        return HCC_ERROR;
    }

    /* step2: get the communicator id */
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_ERROR("Disconnect tunnel(" << Id() << ") async failed as communicator is invalid");
        return HCC_NOT_INITIALIZED;
    }

    /* step3: build and serialize the disconnect request */
    HccTunnelCtrlInfo disconnectInfo(communicator_->Id(), INVALID_ID, Id(), INVALID_ID, 0);
    hcc_tunnel_info_t info{};
    Result result = disconnectInfo.Export(&info, 0);
    TcpMessage message;
    bool serialized = (result == GEN_OK && HccSvrDisconnectReq::Serialize(message, info));
    HccFreeTunnelInfo(info);

    /* step4: handle the failure case first */
    if (UNLIKELY(!serialized)) {
        HCC_LOG_ERROR("Disconnect tunnel(" << Id() << ") async failed as build disconnect request failed");
        return HandleDisconnectFailure(ctx, handler, HCC_ERROR);
    }

    /* step5: drive the success transition */
    TunnelEvent event = TCP_DISCONNECT_MSG_SENT_SUCCESS;
    result = ChangeStateAndDoAction(event, message);
    if (LIKELY(result == HCC_OK)) {
        return HCC_OK;
    }

    HCC_LOG_ERROR("Disconnect tunnel(" << Id() << ") async failed as change state with action failed, result(" << result
                                       << ")");
    return HandleDisconnectFailure(ctx, handler, result);
}

Result HccServerO2OTunnel::HandleDisconnectFailure(uint64_t ctx, HccServerAsyncConnectionHandler handler,
                                                   Result reason) noexcept
{
    TunnelEvent event = TCP_DISCONNECT_MSG_SENT_FAILED;
    Result actionResult = ChangeStateAndDoAction(event, TcpMessage::Dummy);
    if (UNLIKELY(actionResult != HCC_OK)) {
        HCC_LOG_ERROR("Disconnect tunnel(" << Id() << ") async failed as change state with action failed, result("
                                           << actionResult << ")");
    }

    if (handler != nullptr) {
        handler(this, ctx, reason);
    }

    return reason;
}

Result HccServerO2OTunnel::OnSocketConnected2Server(const TcpSocketPtr &socket) noexcept
{
    /* note: this function only called by TcpClient */
    /* step1: check socket */
    HCC_ASSERT_MSG_RETURN(socket != nullptr, "Handle socket connected failed as socket is null", HCC_INVALID_PARAM);
    int fd = socket->Fd();
    if (UNLIKELY(fd < 0)) {
        HCC_LOG_ERROR("Handle socket connected failed as socket is invalid, tunnel id(" << Id() << ")");
        return HCC_INVALID_PARAM;
    }

    /* step2: check the tunnel stage, it must be connecting */
    if (UNLIKELY(Stage() != TUNNEL_INITED)) {
        HCC_LOG_ERROR("Handle socket connected failed as tunnel stage(" << Stage() << ") is invalid, tunnel id(" << Id()
                                                                        << ")");
        return HCC_ERROR;
    }

    /* step3: the connection must be an issued connect */
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_ERROR("Handle socket connected failed as communicator is invalid, tunnel id(" << Id() << ")");
        return HCC_NOT_INITIALIZED;
    }
    /* maybe deleted by timer when timeout */
    Result result = communicator_->CheckIssuedConnect(Id());
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_INFO("Handle socket connected failed as issued connect not found, tunnel id(" << Id() << "), result("
                                                                                              << result << ")");
        return result;
    }

    /* step4: create the lambda of ChangeStateWithAction, it is also used when the following steps fail */
    hcc_tunnel_info_t info{};
    auto ChangeState = [this, &info](TunnelEvent event) {
        HccFreeTunnelInfo(info);
        (void)ChangeStateAndDoAction(event, TcpMessage::Dummy);
    };

    /* step5: bind the socket and prepare the connect request */
    SetSocket(socket);
    result = ExportLinkInfo(0, &info);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Handle socket connected failed as export tunnel info failed, tunnel id(" << Id() << "), result("
                                                                                                << result << ")");
        ChangeState(TCP_INFO_MSG_SENT_FAILED);
        (void)communicator_->RemoveIssuedConnectAndDoCallback(Id());
        return HCC_ERROR;
    }

    TcpMessage message;
    if (UNLIKELY(!HccSvrConnectReq::Serialize(message, info))) {
        HCC_LOG_ERROR("Handle socket connected failed as serialize connect request failed, tunnel id(" << Id() << ")");
        ChangeState(TCP_INFO_MSG_SENT_FAILED);
        (void)communicator_->RemoveIssuedConnectAndDoCallback(Id());
        return HCC_ERROR;
    }

    /* step6: send the connect request and enter the info sent stage */
    result = SendMessageToPeer(message, 0);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Handle socket connected failed as send connect request failed, tunnel id("
                      << Id() << "), result(" << result << ")");
        ChangeState(TCP_INFO_MSG_SENT_FAILED);
        (void)communicator_->RemoveIssuedConnectAndDoCallback(Id());
        return result;
    }
    ChangeState(TCP_INFO_MSG_SENT_SUCCESS);

    HCC_LOG_DEBUG("Handle socket connected successfully, tunnel id(" << Id() << ")");
    return HCC_OK;
}

Result HccServerO2OTunnel::OnMessageReceived(const TcpSocketPtr &socket, const TcpMessage &msg) noexcept
{
    (void)socket;

    /* step1: no need to check param again, get opcode from message */
    uint8_t opcode = msg.opcode;

    /* step2: filter invalid opcode and log warning message */
    TunnelEvent event = TUNNEL_EVENT_COUNT;
    switch (opcode) {
        case HS_OP_CONNECT_REQ:
            event = TCP_INFO_MSG_RECEIVED_SUCCESS;
            break;
        case HS_OP_CONNECT_REQ_CONFIRM:
            event = TCP_CONFIRM_MSG_RECEIVED;
            break;
        default:
            HCC_LOG_WARN("Handle message received, ignore opcode(" << opcode << "), tunnel id(" << Id() << ")");
            return HCC_OK;
    }

    /* step3: do stage change action based on opcode */
    return ChangeStateAndDoAction(event, msg);
}

Result HccServerO2OTunnel::ChangeStateAndDoAction(TunnelEvent &event, const TcpMessage &msg) noexcept
{
    /* step1: look up the transition and its action */
    TunnelStage current = Stage();
    TunnelAction action = ACTION_NONE;
    TunnelStage next = current;
    if (role_ == TUNNEL_ROLE_SERVER) {
        next = ServerNextStageAndAction(event, current, action);
    } else {
        next = ClientNextStageAndAction(event, current, action);
    }
    if (UNLIKELY(next == current)) {
        HCC_LOG_ERROR("Change state with action failed as event(" << event << ") is invalid in stage(" << current
                                                                  << "), tunnel id(" << Id() << ")");
        return HCC_ERROR;
    }
    HCC_LOG_DEBUG("Change state with action, tunnel id(" << Id() << "), role(" << role_ << "), stage(" << current
                                                         << "), event(" << event << "), next stage(" << next
                                                         << "), action(" << action << ")");

    /* step2: execute the action before entering the next stage */
    Result result = ExecuteAction(action, msg);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Change state with action failed, tunnel id(" << Id() << "), action(" << action << "), result("
                                                                    << result << ")");
        return result;
    }

    /* step3: enter the next stage */
    tunnelStage_.store(next, std::memory_order_release);
    return HCC_OK;
}

Result HccServerO2OTunnel::ExecuteAction(TunnelAction action, const TcpMessage &msg) noexcept
{
    switch (action) {
        case ACTION_NONE:
            return HCC_OK;
        case ACTION_IMPORT:
            return ActionImport(msg);
        case ACTION_UNIMPORT:
            return ActionUnImport();
        case ACTION_SEND_CONFIRM:
            return ActionSendConfirmMsg();
        case ACTION_CALLBACK_2_USER:
            return ActionCallback2User();
        case ACTION_SEND_DISCONNECT_INFO:
            return ActionSendDisconnectInfo();
        case ACTION_DESTROY_ASYNC:
            return ActionDestroyAsync();
        case ACTION_DELETE_RESOURCE:
            return ActionDeleteResource();
        default:
            HCC_LOG_ERROR("Execute action failed as action(" << action << ") is unknown, tunnel id(" << Id() << ")");
            return HCC_INVALID_PARAM;
    }
}

Result HccServerO2OTunnel::ActionImport(const TcpMessage &msg) noexcept
{
    /* step1: deserialize tunnel info */
    hcc_tunnel_info_t info{};
    if (UNLIKELY(!HccSvrConnectReq::Deserialize(msg, info))) {
        HCC_LOG_ERROR("Import action failed as deserialize tunnel info failed, conn("
                      << (socket_ != nullptr ? socket_->GetConnString() : std::string("null")) << "), tunnel id("
                      << Id() << "), opcode(" << msg.opcode << ")");
        return HCC_ERROR;
    }

    /* step2: import */
    Result result = ImportLinkInfo(0, &info);
    HccFreeTunnelInfo(info);

    /* step3: define lambda function to execute change state */
    auto ChangeState = [this](TunnelEvent event) { (void)ChangeStateAndDoAction(event, TcpMessage::Dummy); };

    /* step4: if successful change state with event IMPORT_SUCCESS */
    if (LIKELY(result == HCC_OK)) {
        ChangeState(IMPORT_SUCCESS);
        return HCC_OK;
    }

    /* step5: if failed, change state with event IMPORT_FAILED to call callback */
    HCC_LOG_ERROR("Import action failed as import link info failed, conn("
                  << (socket_ != nullptr ? socket_->GetConnString() : std::string("null")) << "), tunnel id(" << Id()
                  << "), result(" << result << ")");
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_WARN("Import action cannot do callback as communicator is null, tunnel id(" << Id() << ")");
    } else {
        ExternalConnectionHandlerPtr handler;
        if (communicator_->RemoveIssuedConnect(Id(), handler) == HCC_OK) {
            if (handler != nullptr && handler->handler != nullptr) {
                handler->handler(handler->tunnel.Get(), handler->usrCtx, result);
            }
        }
    }
    ChangeState(IMPORT_FAILED);

    /* step6: close socket */
    if (socket_ != nullptr) {
        socket_->Disconnect();
    }

    return result;
}

Result HccServerO2OTunnel::ActionUnImport() noexcept
{
    /* the unimport interface is not implemented yet */
    HCC_LOG_DEBUG("Unimport action is not implemented yet, tunnel id(" << Id() << ")");
    return HCC_OK;
}

Result HccServerO2OTunnel::ActionSendConfirmMsg() noexcept
{
    /* step1: build the confirmation, the local info was already exported and imported */
    TcpMessage message;
    message.opcode = HS_OP_CONNECT_REQ_CONFIRM;
    message.result = static_cast<int16_t>(HccSvrConnectResp::RC_CONN_OK);

    /* step2: send the confirmation to the peer */
    Result result = SendMessageToPeer(message, 0);
    if (UNLIKELY(result == HCC_OK)) {
        return result;
    }

    /* step3: change to next stage with TCP_CONFIRM_MSG_SENT_FAILED and close socket */
    HCC_LOG_ERROR("Send confirm action failed as send message failed, conn("
                  << (socket_ != nullptr ? socket_->GetConnString() : std::string("null")) << "), tunnel id(" << Id()
                  << "), result(" << result << ")");
    TunnelEvent event = TCP_CONFIRM_MSG_SENT_FAILED;
    (void)ChangeStateAndDoAction(event, TcpMessage::Dummy);
    if (socket_ != nullptr) {
        socket_->Disconnect();
    }

    /* step4: do callback for client */
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_WARN("Send confirm action cannot do callback as communicator is null, tunnel id(" << Id() << ")");
        return result;
    }
    ExternalConnectionHandlerPtr handler;
    if (communicator_->RemoveIssuedConnect(Id(), handler) == HCC_OK) {
        if (handler != nullptr && handler->handler != nullptr) {
            handler->handler(handler->tunnel.Get(), handler->usrCtx, result);
        }
    }

    return result;
}

Result HccServerO2OTunnel::ActionCallback2User() noexcept
{
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_WARN("Callback to user failed as communicator is null, tunnel id(" << Id() << ")");
        return HCC_OK;
    }

    /* for server */
    if (role_ == TUNNEL_ROLE_SERVER) {
        /* the server tunnel reports through the registered lifecycle handler */
        if (communicator_->tunnelLifecycleHandler_.tunnelLifecycleHandler_ != nullptr) {
            communicator_->tunnelLifecycleHandler_.tunnelLifecycleHandler_(
                static_cast<hcc_tunnel_t>(this), communicator_->tunnelLifecycleHandler_.usrCtx, HCC_OK);
        }
        return HCC_OK;
    }

    /* for client, the client connection callback is bound to the issued connect */
    ExternalConnectionHandlerPtr handler;
    if (communicator_->RemoveIssuedConnect(Id(), handler) == HCC_OK) {
        if (handler != nullptr && handler->handler != nullptr) {
            handler->handler(handler->tunnel.Get(), handler->usrCtx, HCC_OK);
        }
    } else {
        HCC_LOG_INFO("Callback to client skipped as issued connect not found, maybe timeout, tunnel id(" << Id() << ")");
    }

    return HCC_OK;
}

Result HccServerO2OTunnel::ActionSendDisconnectInfo() noexcept
{
    /* step1: check the communicator */
    if (UNLIKELY(communicator_ == nullptr)) {
        HCC_LOG_ERROR("Send disconnect info action failed as communicator is null, tunnel id(" << Id() << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step2: build and export the disconnect info */
    HccTunnelCtrlInfo disconnectInfo(communicator_->Id(), INVALID_ID, Id(), INVALID_ID, 0);
    hcc_tunnel_info_t info{};
    if (UNLIKELY(disconnectInfo.Export(&info, 0) != GEN_OK)) {
        HCC_LOG_ERROR("Send disconnect info action failed as export info failed, conn("
                      << (socket_ != nullptr ? socket_->GetConnString() : std::string("null")) << "), tunnel id("
                      << Id() << ")");
        return HCC_ERROR;
    }

    /* step3: serialize the disconnect request */
    TcpMessage message;
    bool serialized = HccSvrDisconnectReq::Serialize(message, info);
    HccFreeTunnelInfo(info);
    if (UNLIKELY(!serialized)) {
        HCC_LOG_ERROR("Send disconnect info action failed as serialize failed, conn("
                      << (socket_ != nullptr ? socket_->GetConnString() : std::string("null")) << "), tunnel id("
                      << Id() << ")");
        return HCC_ERROR;
    }

    /* step4: send the disconnect request to the peer */
    Result result = SendMessageToPeer(message, 0);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Send disconnect info action failed as send message failed, tunnel id(" << Id() << "), result("
                                                                                              << result << ")");
        return result;
    }

    return HCC_OK;
}

Result HccServerO2OTunnel::ActionDestroyAsync() noexcept
{
    /* the asynchronous destroyer is not bound to the tunnel yet */
    HCC_LOG_DEBUG("Destroy async action is not implemented yet, tunnel id(" << Id() << ")");
    return HCC_OK;
}

Result HccServerO2OTunnel::ActionDeleteResource() noexcept
{
    UnInit(0);
    return HCC_OK;
}

Result HccServerO2OTunnel::SendMessageToPeer(const TcpMessage &message, uint32_t flags) noexcept
{
    (void)flags;

    /* step1: check the socket */
    if (UNLIKELY(socket_ == nullptr)) {
        HCC_LOG_ERROR("Send message to peer failed as socket is null, tunnel id(" << Id() << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step2: send the message through the socket */
    Result result = socket_->BlockSend(message);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Send message to peer failed, tunnel id(" << Id() << "), opcode(" << message.opcode
                                                                << "), result(" << result << ")");
        return result;
    }

    return HCC_OK;
}

} // namespace openDCC
} // namespace ock
