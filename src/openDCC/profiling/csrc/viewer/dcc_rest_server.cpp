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

#include "dcc_rest_server.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <sstream>

#include "dcc_prof_logger.h"

namespace ock {
namespace openDCC {
namespace profiling {

namespace {
constexpr int LISTEN_BACKLOG = 16;
constexpr int POLL_TIMEOUT_MS = 100;
constexpr int CLIENT_TIMEOUT_SEC = 1;
constexpr size_t REQUEST_BUFFER_SIZE = 2048;
#ifdef MSG_NOSIGNAL
constexpr int SEND_FLAGS = MSG_NOSIGNAL;
#else
constexpr int SEND_FLAGS = 0;
#endif

void CloseFd(int &fd) noexcept
{
    if (fd >= 0) {
        (void)::close(fd);
        fd = -1;
    }
}
} // namespace

RestServer::~RestServer()
{
    Stop();
}

int RestServer::Start(uint16_t port, Handler handler)
{
    if (running_) {
        return 0;
    }
    if (handler == nullptr) {
        DCC_LOG_ERROR("profile REST server start failed, handler is null");
        return -1;
    }

    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) {
        DCC_LOG_ERROR("profile REST server socket failed, errno " << errno << ", " << std::strerror(errno));
        return -1;
    }

    int reuse = 1;
    (void)::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(listenFd_, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) < 0) {
        DCC_LOG_ERROR("profile REST server bind failed, port " << port << ", errno " << errno << ", "
                                                               << std::strerror(errno));
        CloseFd(listenFd_);
        return -1;
    }
    if (::listen(listenFd_, LISTEN_BACKLOG) < 0) {
        DCC_LOG_ERROR("profile REST server listen failed, port " << port << ", errno " << errno << ", "
                                                                 << std::strerror(errno));
        CloseFd(listenFd_);
        return -1;
    }

    handler_ = std::move(handler);
    running_ = true;
    thread_ = std::thread(&RestServer::Loop, this);
    DCC_LOG_INFO("profile REST server listening on 127.0.0.1:" << port);
    return 0;
}

void RestServer::Stop() noexcept
{
    if (!running_) {
        return;
    }

    running_ = false;
    if (thread_.joinable()) {
        thread_.join();
    }
    CloseFd(listenFd_);
    handler_ = nullptr;
}

void RestServer::Loop() noexcept
{
    while (running_) {
        pollfd pfd{listenFd_, POLLIN, 0};
        const int ret = ::poll(&pfd, 1, POLL_TIMEOUT_MS);
        if (!running_) {
            break;
        }
        if (ret <= 0 || (pfd.revents & POLLIN) == 0) {
            continue;
        }

        const int clientFd = ::accept(listenFd_, nullptr, nullptr);
        if (clientFd < 0) {
            continue;
        }
        ServeClient(clientFd);
        (void)::close(clientFd);
    }
}

void RestServer::ServeClient(int clientFd) noexcept
{
    timeval timeout{CLIENT_TIMEOUT_SEC, 0};
    (void)::setsockopt(clientFd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    (void)::setsockopt(clientFd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    char request[REQUEST_BUFFER_SIZE];
    const ssize_t received = ::recv(clientFd, request, sizeof(request) - 1, 0);
    if (received <= 0) {
        return;
    }
    request[received] = '\0';

    const std::string body = handler_ != nullptr ? handler_() : std::string();
    std::ostringstream response;
    response << "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: " << body.size()
             << "\r\nConnection: close\r\n\r\n" << body;
    const auto data = response.str();

    size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t ret = ::send(clientFd, data.data() + sent, data.size() - sent, SEND_FLAGS);
        if (ret <= 0) {
            return;
        }
        sent += static_cast<size_t>(ret);
    }
}

} // namespace profiling
} // namespace openDCC
} // namespace ock
