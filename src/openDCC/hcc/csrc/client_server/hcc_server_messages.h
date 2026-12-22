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
#ifndef MF_OPENDCC_HCC_SERVER_MESSAGES_H
#define MF_OPENDCC_HCC_SERVER_MESSAGES_H
#include "genetty_def.h"
#include "hcc_def.h"
#include "common/genetty_socket.h"

#include <cstdint>

namespace ock {
namespace openDCC {

enum HccSvrReqOp : uint8_t {
    HS_OP_INVALID_REQ = 0,
    HS_OP_CONNECT_REQ,
    HS_OP_CONNECT_REQ_CONFIRM,
    HS_OP_DISCONNECT_REQ,
    HS_OP_DISCONNECT_REQ_CONFIRM,
};

enum HccSvrRespOp : uint8_t {
    HS_OP_INVALID_RESP = 0,
    HS_OP_CONNECT_RESP,
    HS_OP_DISCONNECT_RESP,
};

struct HccSvrConnectReq {
    static bool Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
    static bool Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
};

struct HccSvrConnectResp {
    enum ConnectRespCode : uint8_t {
        RC_CONN_OK = 0,            /* connect successfully */
        RC_TUNNEL_CREATE_FAILED,   /* create tunnel failed */
        RC_TUNNEL_NOT_FOUND,       /* tunnel not found */
        RC_TUNNEL_IMPORTED_FAILED, /* import tunnel failed */
    };

    static bool Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
    static bool Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
};

struct HccSvrDisconnectReq {
    static bool Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
    static bool Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
};

struct HccSvrDisconnectResp {
    static bool Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
    static bool Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept;
};

/* all output operators of the messages are declared together */
std::ostream &operator<<(std::ostream &os, HccSvrReqOp op) noexcept;
std::ostream &operator<<(std::ostream &os, HccSvrRespOp op) noexcept;
std::ostream &operator<<(std::ostream &os, HccSvrConnectResp::ConnectRespCode code) noexcept;

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_SERVER_MESSAGES_H
