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
#ifndef MF_OPENDCC_HCC_SERVER_H
#define MF_OPENDCC_HCC_SERVER_H

#include "hcc_types_server.h"
#include "common/genetty_socket.h"

#include <mutex>

namespace ock {
namespace openDCC {
class HccServerClient final : public Referable {
public:
    explicit HccServerClient(const HccCommunicatorPtr &communicator) noexcept : communicator_(communicator) {}
    ~HccServerClient() override
    {
        Stop();
    }

    Result Start(const TcpServerOptions &options) noexcept;
    void Stop() noexcept;

    Result ConnectAsync(const std::string &ip, uint16_t port, uint64_t tunnelId) noexcept;

private:
    void StopInner() noexcept;
    Result HandleMessage(const TcpSocketPtr &socket, TcpMessage &msg, uint32_t flags) noexcept;
    Result HandleSocketCreated(const TcpSocketPtr &socket, uint32_t flags) noexcept;

private:
    std::mutex mutex_;                /* mutex for all things */
    bool started_ = false;            /* started or not */
    TcpServerPtr socketServer_;       /* socket server */
    TcpServerOptions options_{};      /* options */
    HccCommunicatorPtr communicator_; /* communicator served by this tcp server */
};
using HccServerClientPtr = Ref<HccServerClient>;

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_SERVER_H
