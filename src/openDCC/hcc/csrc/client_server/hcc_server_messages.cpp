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
 * @file hcc_server_messages.cpp
 * @brief Implementation of the internal HCC server messages.
 */

#include "hcc_server_messages.h"

#include "common/hcc_logger.h"

#include <cstddef>
#include <cstdlib>
#include <cstring>

namespace ock {
namespace openDCC {
bool HccSvrConnectReq::Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the tunnel info */
    if (UNLIKELY(info.data == nullptr || info.length == 0)) {
        HCC_LOG_ERROR("Serialize connect request failed as tunnel info is invalid, length(" << info.length << ")");
        return false;
    }

    /* step2: copy the tunnel info data, the message data size carries the length */
    auto buffer = static_cast<char *>(malloc(info.length));
    if (UNLIKELY(buffer == nullptr)) {
        HCC_LOG_ERROR("Serialize connect request failed as malloc failed, size(" << info.length << ")");
        return false;
    }
    (void)memcpy(buffer, info.data, info.length);

    msg.opcode = HS_OP_CONNECT_REQ;
    msg.dataSize = info.length;
    msg.data = buffer;
    msg.ownData = true;
    return true;
}

bool HccSvrConnectReq::Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the message, the message data size is the tunnel info length */
    if (UNLIKELY((msg.opcode != HS_OP_CONNECT_REQ && msg.opcode != HS_OP_CONNECT_REQ_CONFIRM) ||
                 msg.data == nullptr || msg.dataSize == 0)) {
        HCC_LOG_ERROR("Deserialize connect request failed as message is invalid, opcode("
                      << static_cast<HccSvrReqOp>(msg.opcode) << "), data size(" << msg.dataSize << ")");
        return false;
    }

    /* step2: copy the tunnel info */
    auto data = static_cast<char *>(malloc(msg.dataSize));
    if (UNLIKELY(data == nullptr)) {
        HCC_LOG_ERROR("Deserialize connect request failed as malloc failed, length(" << msg.dataSize << ")");
        return false;
    }
    (void)memcpy(data, msg.data, msg.dataSize);

    info.data = data;
    info.length = msg.dataSize;
    return true;
}

bool HccSvrConnectResp::Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the tunnel info */
    if (UNLIKELY(info.data == nullptr || info.length == 0)) {
        HCC_LOG_ERROR("Serialize connect response failed as tunnel info is invalid, length(" << info.length << ")");
        return false;
    }

    /* step2: copy the tunnel info data, the message data size carries the length */
    auto buffer = static_cast<char *>(malloc(info.length));
    if (UNLIKELY(buffer == nullptr)) {
        HCC_LOG_ERROR("Serialize connect response failed as malloc failed, size(" << info.length << ")");
        return false;
    }
    (void)memcpy(buffer, info.data, info.length);

    msg.opcode = HS_OP_CONNECT_RESP;
    msg.dataSize = info.length;
    msg.data = buffer;
    msg.ownData = true;
    return true;
}

bool HccSvrConnectResp::Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the message, the message data size is the tunnel info length */
    if (UNLIKELY(msg.opcode != HS_OP_CONNECT_RESP || msg.data == nullptr || msg.dataSize == 0)) {
        HCC_LOG_ERROR("Deserialize connect response failed as message is invalid, opcode("
                      << static_cast<HccSvrRespOp>(msg.opcode) << "), data size(" << msg.dataSize << ")");
        return false;
    }

    /* step2: copy the tunnel info */
    auto data = static_cast<char *>(malloc(msg.dataSize));
    if (UNLIKELY(data == nullptr)) {
        HCC_LOG_ERROR("Deserialize connect response failed as malloc failed, length(" << msg.dataSize << ")");
        return false;
    }
    (void)memcpy(data, msg.data, msg.dataSize);

    info.data = data;
    info.length = msg.dataSize;
    return true;
}

bool HccSvrDisconnectReq::Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the tunnel info */
    if (UNLIKELY(info.data == nullptr || info.length == 0)) {
        HCC_LOG_ERROR("Serialize disconnect request failed as tunnel info is invalid, length(" << info.length << ")");
        return false;
    }

    /* step2: copy the tunnel info data, the message data size carries the length */
    auto buffer = static_cast<char *>(malloc(info.length));
    if (UNLIKELY(buffer == nullptr)) {
        HCC_LOG_ERROR("Serialize disconnect request failed as malloc failed, size(" << info.length << ")");
        return false;
    }
    (void)memcpy(buffer, info.data, info.length);

    msg.opcode = HS_OP_DISCONNECT_REQ;
    msg.dataSize = info.length;
    msg.data = buffer;
    msg.ownData = true;
    return true;
}

bool HccSvrDisconnectReq::Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the message, the message data size is the tunnel info length */
    if (UNLIKELY(msg.opcode != HS_OP_DISCONNECT_REQ || msg.data == nullptr || msg.dataSize == 0)) {
        HCC_LOG_ERROR("Deserialize disconnect request failed as message is invalid, opcode("
                      << static_cast<HccSvrReqOp>(msg.opcode) << "), data size(" << msg.dataSize << ")");
        return false;
    }

    /* step2: copy the tunnel info */
    auto data = static_cast<char *>(malloc(msg.dataSize));
    if (UNLIKELY(data == nullptr)) {
        HCC_LOG_ERROR("Deserialize disconnect request failed as malloc failed, length(" << msg.dataSize << ")");
        return false;
    }
    (void)memcpy(data, msg.data, msg.dataSize);

    info.data = data;
    info.length = msg.dataSize;
    return true;
}

bool HccSvrDisconnectResp::Serialize(TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the tunnel info */
    if (UNLIKELY(info.data == nullptr || info.length == 0)) {
        HCC_LOG_ERROR("Serialize disconnect response failed as tunnel info is invalid, length(" << info.length << ")");
        return false;
    }

    /* step2: copy the tunnel info data, the message data size carries the length */
    auto buffer = static_cast<char *>(malloc(info.length));
    if (UNLIKELY(buffer == nullptr)) {
        HCC_LOG_ERROR("Serialize disconnect response failed as malloc failed, size(" << info.length << ")");
        return false;
    }
    (void)memcpy(buffer, info.data, info.length);

    msg.opcode = HS_OP_DISCONNECT_RESP;
    msg.dataSize = info.length;
    msg.data = buffer;
    msg.ownData = true;
    return true;
}

bool HccSvrDisconnectResp::Deserialize(const TcpMessage &msg, hcc_tunnel_info_t &info) noexcept
{
    /* step1: check the message, the message data size is the tunnel info length */
    if (UNLIKELY(msg.opcode != HS_OP_DISCONNECT_RESP || msg.data == nullptr || msg.dataSize == 0)) {
        HCC_LOG_ERROR("Deserialize disconnect response failed as message is invalid, opcode("
                      << static_cast<HccSvrRespOp>(msg.opcode) << "), data size(" << msg.dataSize << ")");
        return false;
    }

    /* step2: copy the tunnel info */
    auto data = static_cast<char *>(malloc(msg.dataSize));
    if (UNLIKELY(data == nullptr)) {
        HCC_LOG_ERROR("Deserialize disconnect response failed as malloc failed, length(" << msg.dataSize << ")");
        return false;
    }
    (void)memcpy(data, msg.data, msg.dataSize);

    info.data = data;
    info.length = msg.dataSize;
    return true;
}

std::ostream &operator<<(std::ostream &os, HccSvrReqOp op) noexcept
{
    switch (op) {
        case HS_OP_CONNECT_REQ:
            os << "HS_OP_CONNECT_REQ";
            break;
        case HS_OP_DISCONNECT_REQ:
            os << "HS_OP_DISCONNECT_REQ";
            break;
        default:
            os << "UNKNOWN_HCC_SVR_REQ_OP(" << static_cast<uint32_t>(op) << ")";
            break;
    }

    return os;
}

std::ostream &operator<<(std::ostream &os, HccSvrRespOp op) noexcept
{
    switch (op) {
        case HS_OP_CONNECT_RESP:
            os << "HS_OP_CONNECT_RESP";
            break;
        case HS_OP_DISCONNECT_RESP:
            os << "HS_OP_DISCONNECT_RESP";
            break;
        default:
            os << "UNKNOWN_HCC_SVR_RESP_OP(" << static_cast<uint32_t>(op) << ")";
            break;
    }

    return os;
}

std::ostream &operator<<(std::ostream &os, HccSvrConnectResp::ConnectRespCode code) noexcept
{
    switch (code) {
        case HccSvrConnectResp::RC_CONN_OK:
            os << "RC_CONN_OK";
            break;
        case HccSvrConnectResp::RC_TUNNEL_CREATE_FAILED:
            os << "RC_TUNNEL_CREATE_FAILED";
            break;
        case HccSvrConnectResp::RC_TUNNEL_NOT_FOUND:
            os << "RC_TUNNEL_NOT_FOUND";
            break;
        case HccSvrConnectResp::RC_TUNNEL_IMPORTED_FAILED:
            os << "RC_TUNNEL_IMPORTED_FAILED";
            break;
        default:
            os << "UNKNOWN_CONNECT_RESP_CODE(" << static_cast<uint32_t>(code) << ")";
            break;
    }

    return os;
}

} // namespace openDCC
} // namespace ock
