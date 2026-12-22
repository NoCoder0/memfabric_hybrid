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
#include "hcc_server_client.h"
#include "hcc_server_o2o_communicator.h"
#include "hcc_def.h"

#include "common/hcc_logger.h"

namespace ock {
namespace openDCC {
Result HccServerClient::Start(const TcpServerOptions &options) noexcept
{
    /* step1: assign options to options_ */
    options_ = options;

    /* step2: take lock and check started_ */
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_) {
        HCC_LOG_DEBUG("Hcc server client already started, ip(" << options_.ip << "), port(" << options_.port << ")");
        return HCC_OK;
    }

    if (communicator_ == nullptr) {
        HCC_LOG_ERROR("Start HccServer failed as communicator_ is null, this is an internal error, ip("
                      << options_.ip << "), port(" << options_.port << ")");
        return HCC_ERROR;
    }

    /* step3: assign handlers to options_ */
    using namespace std::placeholders;
    options_.messageHandler = std::bind(&HccServerClient::HandleMessage, this, _1, _2, _3);
    options_.socketCreatedHandler = std::bind(&HccServerClient::HandleSocketCreated, this, _1, _2);

    /* step4: create tcpserver to tmp object */
    auto server = mf::MakeRef<TcpServer>();
    if (server == nullptr) {
        HCC_LOG_ERROR("Start hcc server client failed as malloc for tcp server failed, ip("
                      << options_.ip << "), port(" << options_.port << ")");
        return HCC_MALLOC_FAILED;
    }

    /* step5: start tcp server */
    Result result = server->Start(options_);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Start hcc server client failed, ip(" << options_.ip << "), port(" << options_.port
                                                            << "), result(" << result << ")");
        return result;
    }

    /* step6: assign to socketServer_ mark started */
    socketServer_ = server;
    started_ = true;
    HCC_LOG_DEBUG("Hcc server client started, ip(" << options_.ip << "), port(" << options_.port << ")");
    return HCC_OK;
}

void HccServerClient::Stop() noexcept
{
    /* step1: take lock and check started_ */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!started_) {
        HCC_LOG_DEBUG("Hcc server client is not started");
        return;
    }

    /* step2: stop socketServer_ if not null then mark to nullptr */
    StopInner();

    /* step3: mark to not started */
    started_ = false;
}

void HccServerClient::StopInner() noexcept
{
    if (socketServer_ != nullptr) {
        socketServer_->Stop();
        socketServer_ = nullptr;
    }

    /* set communicator to nullptr to failed to destroy as they are referred by each other */
    communicator_ = nullptr;
}

Result HccServerClient::ConnectAsync(const std::string &ip, uint16_t port, uint64_t tunnelId) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(!ip.empty(), "Invalid param, ip is empty", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(port != 0, "Invalid param, port is 0", HCC_INVALID_PARAM);

    /* step2: check init with scoped lock, assign TcpServer to tmp one */
    TcpServerPtr server;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!started_ || socketServer_ == nullptr) {
            HCC_LOG_ERROR("Connect async failed as hcc server is not started, tunnel id(" << tunnelId << "), ip("
                                                                                          << ip << "), port(" << port
                                                                                          << ")");
            return HCC_NOT_INITIALIZED;
        }
        server = socketServer_;
    }

    /* step3: issue the async connection through the tcp server */
    Result result = server->ConnectToPeerAsync(ip, port, tunnelId);
    if (UNLIKELY(result != HCC_OK)) {
        HCC_LOG_ERROR("Connect async failed as issue connect failed, tunnel id(" << tunnelId << "), ip(" << ip
                                                                                 << "), port(" << port << "), result("
                                                                                 << result << ")");
        return result;
    }

    HCC_LOG_DEBUG("Connect async issued, tunnel id(" << tunnelId << "), ip(" << ip << "), port(" << port << ")");
    return HCC_OK;
}

Result HccServerClient::HandleMessage(const TcpSocketPtr &socket, TcpMessage &msg, uint32_t flags) noexcept
{
    (void)flags;
    HCC_ASSERT_MSG_RETURN(socket.Get() != nullptr, "Invalid param, socket is null", HCC_INVALID_PARAM);

    HccCommunicatorPtr communicator;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        communicator = communicator_;
    }

    if (communicator == nullptr) {
        HCC_LOG_WARN("Handle message failed as communicator is not registered, fd(" << socket->Fd() << ")");
        return HCC_NOT_FOUND;
    }

    HccServerO2OCommunicator *serverCommunicator = nullptr;
    if (communicator->Mode() == TM_ONE_2_ONE) {
        serverCommunicator = dynamic_cast<HccServerO2OCommunicator *>(communicator.Get());
    }

    if (serverCommunicator == nullptr) {
        HCC_LOG_ERROR("Handle message failed as communicator is invalid, mode("
                      << communicator->Mode() << "), fd(" << socket->Fd() << ")");
        return HCC_ERROR;
    }

    return serverCommunicator->OnPeerMessage(socket, msg);
}

Result HccServerClient::HandleSocketCreated(const TcpSocketPtr &socket, uint32_t flags) noexcept
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(socket.Get() != nullptr, "Invalid param, socket is null", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(socket->Fd() != -1, "Invalid param, socket fd is -1", HCC_INVALID_PARAM);

    /* step2: skip server accepted socket */
    if (!socket->IsClient()) {
        HCC_LOG_DEBUG("No need to process for accept socket");
        return HCC_OK;
    }

    /* step3: get communicator directly */
    HccCommunicatorPtr communicator;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        communicator = communicator_;
    }
    if (communicator == nullptr) {
        HCC_LOG_WARN("Handle socket created failed as communicator is not registered, fd(" << socket->Fd() << ")");
        return HCC_NOT_FOUND;
    }

    /* step4: call communicator handle socket created */
    HccServerO2OCommunicator *serverCommunicator = nullptr;
    if (communicator->Mode() == TM_ONE_2_ONE) {
        serverCommunicator = dynamic_cast<HccServerO2OCommunicator *>(communicator.Get());
    }

    if (serverCommunicator == nullptr) {
        HCC_LOG_ERROR("Handle socket created failed as communicator is invalid, mode("
                      << communicator->Mode() << "), fd(" << socket->Fd() << ")");
        return HCC_ERROR;
    }

    return serverCommunicator->OnClientConnected2Server(socket);
}
} // namespace openDCC
} // namespace ock
