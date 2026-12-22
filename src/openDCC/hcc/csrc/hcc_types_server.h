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
 * @file hcc_types_server.h
 * @brief Internal type definitions used by the HCC server.
 */
#ifndef MF_OPENDCC_HCC_SERVER_TYPES_H
#define MF_OPENDCC_HCC_SERVER_TYPES_H

#include "hcc_types.h"

#include <cstdlib>

namespace ock {
namespace openDCC {
class HccServerO2OCommunicator;
class HccServerO2OTunnel;
using HccServerO2OCommunicatorPtr = Ref<HccServerO2OCommunicator>;
using HccServerO2OTunnelPtr = Ref<HccServerO2OTunnel>;

struct ExternalConnectionHandler : public Referable {
    HccServerAsyncConnectionHandler handler = nullptr; /* connect callback */
    uint64_t usrCtx = 0;                               /* user context passed to the callback */
    HccTunnelPtr tunnel;                               /* communicator id */
    std::string ip;                                    /* peer ip address */
    uint32_t timeoutMs = 0;                            /* connect timeout, in milliseconds */
    uint16_t port = 0;                                 /* peer port */
};
using ExternalConnectionHandlerPtr = Ref<ExternalConnectionHandler>;

struct ExternalServerHandler {
    HccServerTunnelHandler tunnelLifecycleHandler_ = nullptr;
    uint64_t usrCtx = 0;
};

std::ostream &operator<<(std::ostream &os, const ExternalConnectionHandler &handler) noexcept;
} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_SERVER_TYPES_H
