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

#ifndef MF_DCC_REST_SERVER_H
#define MF_DCC_REST_SERVER_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

namespace ock {
namespace openDCC {
namespace profiling {

/* Minimal HTTP server, it returns the text produced by the handler for every GET request. */
class RestServer final {
public:
    using Handler = std::function<std::string()>;

    RestServer() = default;
    ~RestServer();

    RestServer(const RestServer &) = delete;
    RestServer &operator=(const RestServer &) = delete;

    int Start(uint16_t port, Handler handler);
    void Stop() noexcept;

private:
    void Loop() noexcept;
    void ServeClient(int clientFd) noexcept;

    int listenFd_ = -1;
    std::atomic<bool> running_{false};
    std::thread thread_;
    Handler handler_;
};

} // namespace profiling
} // namespace openDCC
} // namespace ock

#endif //MF_DCC_REST_SERVER_H
