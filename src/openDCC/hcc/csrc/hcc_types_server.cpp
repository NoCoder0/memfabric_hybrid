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
#include "hcc_types_server.h"
#include "hcc_types_tunnel.h"

#include <string>

namespace ock {
namespace openDCC {

std::ostream &operator<<(std::ostream &os, const ExternalConnectionHandler &handler) noexcept
{
    os << "external connection handler [ip: " << handler.ip << ", port: " << handler.port
       << ", callback: " << (handler.handler != nullptr) << ", timeout ms: " << handler.timeoutMs
       << ", user ctx: " << handler.usrCtx << ", tunnel id: " << (handler.tunnel != nullptr ? handler.tunnel->Id() : 0)
       << "]";
    return os;
}

} // namespace openDCC
} // namespace ock
