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
 * @file hcc_types_tunnel.cpp
 * @brief Implementation of the internal tunnel types of the HCC module.
 */

#include "hcc_types_tunnel.h"

namespace ock {
namespace openDCC {
std::atomic<uint64_t> HccTunnel::TUNNEL_NEXT_ID{0};
std::ostream &operator<<(std::ostream &os, TunnelStage stage) noexcept
{
    switch (stage) {
        case TUNNEL_INITED:
            os << "TUNNEL_INITED";
            break;
        case TUNNEL_INFO_SENT:
            os << "TUNNEL_INFO_SENT";
            break;
        case TUNNEL_INFO_RECEIVED:
            os << "TUNNEL_INFO_RECEIVED";
            break;
        case TUNNEL_PEER_IMPORTED:
            os << "TUNNEL_PEER_IMPORTED";
            break;
        case TUNNEL_CONFIRM_SENT:
            os << "TUNNEL_CONFIRM_SENT";
            break;
        case TUNNEL_ESTABLISHED:
            os << "TUNNEL_ESTABLISHED";
            break;
        case TUNNEL_DISCONNECTED:
            os << "TUNNEL_DISCONNECTED";
            break;
        default:
            os << "UNKNOWN_TUNNEL_STAGE(" << static_cast<uint32_t>(stage) << ")";
            break;
    }

    return os;
}

struct TunnelStageTransitionEntry {
    TunnelEvent event;
    TunnelStage currentStage;
    TunnelStage nextStage;
    TunnelAction nextAction;
};

static TunnelStageTransitionEntry clientTunnelTable[] = {
    /* handshake message is sent to the peer, enter the info sent stage */
    {TCP_INFO_MSG_SENT_SUCCESS, TUNNEL_INITED, TUNNEL_INFO_SENT, ACTION_NONE},
    {TCP_INFO_MSG_SENT_FAILED, TUNNEL_INITED, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    /* the peer info is received, import it and enter the info received stage */
    {TCP_INFO_MSG_RECEIVED_SUCCESS, TUNNEL_INFO_SENT, TUNNEL_INFO_RECEIVED, ACTION_IMPORT},
    {TCP_INFO_MSG_RECEIVE_TIMEOUT, TUNNEL_INFO_SENT, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    /* the peer link info is imported, send the confirm to the peer */
    {IMPORT_SUCCESS, TUNNEL_INFO_RECEIVED, TUNNEL_PEER_IMPORTED, ACTION_SEND_CONFIRM},
    {IMPORT_FAILED, TUNNEL_INFO_RECEIVED, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    /* the confirm message is sent, wait for the peer confirm */
    {TCP_CONFIRM_MSG_SENT_SUCCESS, TUNNEL_PEER_IMPORTED, TUNNEL_CONFIRM_SENT, ACTION_NONE},
    {TCP_CONFIRM_MSG_SENT_FAILED, TUNNEL_PEER_IMPORTED, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    {TCP_CONFIRM_MSG_RECEIVED, TUNNEL_CONFIRM_SENT, TUNNEL_ESTABLISHED, ACTION_CALLBACK_2_USER},
    {TCP_CONFIRM_MSG_RECEIVE_TIMEOUT, TUNNEL_CONFIRM_SENT, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    /* disconnect handshake */
    {TCP_DISCONNECT_MSG_SENT_SUCCESS, TUNNEL_ESTABLISHED, TUNNEL_DISCONNECTING, ACTION_SEND_DISCONNECT_INFO},
    {TCP_DISCONNECT_MSG_SENT_FAILED, TUNNEL_ESTABLISHED, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    {TCP_DISCONNECT_CONFIRM_MSG_RECEIVED, TUNNEL_DISCONNECTING, TUNNEL_DISCONNECTED, ACTION_UNIMPORT},
    {TCP_DISCONNECT_CONFIRM_MSG_RECEIVE_TIMEOUT, TUNNEL_DISCONNECTING, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    /* asynchronous destroy */
    {ASYNC_DESTROY_STARTED, TUNNEL_DISCONNECTED, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    {ASYNC_DESTROY_FINISHED, TUNNEL_DESTROYING, TUNNEL_FINISHED, ACTION_DELETE_RESOURCE}};

static TunnelStageTransitionEntry serverTunnelTable[] = {
    /* the peer info is received first on the accepted socket */
    {TCP_INFO_MSG_RECEIVED_SUCCESS, TUNNEL_INITED, TUNNEL_INFO_RECEIVED, ACTION_IMPORT},
    {TCP_INFO_MSG_RECEIVE_TIMEOUT, TUNNEL_INITED, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    /* the peer info is imported, send the confirm carrying the local info */
    {IMPORT_SUCCESS, TUNNEL_INFO_RECEIVED, TUNNEL_PEER_IMPORTED, ACTION_SEND_CONFIRM},
    {IMPORT_FAILED, TUNNEL_INFO_RECEIVED, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    /* the confirm is sent, wait for the peer confirm */
    {TCP_CONFIRM_MSG_SENT_SUCCESS, TUNNEL_PEER_IMPORTED, TUNNEL_CONFIRM_SENT, ACTION_NONE},
    {TCP_CONFIRM_MSG_SENT_FAILED, TUNNEL_PEER_IMPORTED, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    {TCP_CONFIRM_MSG_RECEIVED, TUNNEL_CONFIRM_SENT, TUNNEL_ESTABLISHED, ACTION_CALLBACK_2_USER},
    {TCP_CONFIRM_MSG_RECEIVE_TIMEOUT, TUNNEL_CONFIRM_SENT, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    /* disconnect handshake */
    {TCP_DISCONNECT_MSG_SENT_SUCCESS, TUNNEL_ESTABLISHED, TUNNEL_DISCONNECTING, ACTION_SEND_DISCONNECT_INFO},
    {TCP_DISCONNECT_MSG_SENT_FAILED, TUNNEL_ESTABLISHED, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    {TCP_DISCONNECT_CONFIRM_MSG_RECEIVED, TUNNEL_DISCONNECTING, TUNNEL_DISCONNECTED, ACTION_UNIMPORT},
    {TCP_DISCONNECT_CONFIRM_MSG_RECEIVE_TIMEOUT, TUNNEL_DISCONNECTING, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    /* asynchronous destroy */
    {ASYNC_DESTROY_STARTED, TUNNEL_DISCONNECTED, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    {ASYNC_DESTROY_FINISHED, TUNNEL_DESTROYING, TUNNEL_FINISHED, ACTION_DELETE_RESOURCE}};

[[maybe_unused]] static TunnelStageTransitionEntry p2pTunnelTable[] = {
    /* p2p tunnels exchange and import the peer link info directly, no tcp handshake messages */
    {IMPORT_SUCCESS, TUNNEL_INITED, TUNNEL_PEER_IMPORTED, ACTION_NONE},
    {IMPORT_FAILED, TUNNEL_INITED, TUNNEL_DESTROYING, ACTION_UNIMPORT},
    /* asynchronous destroy */
    {ASYNC_DESTROY_STARTED, TUNNEL_INITED, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    {ASYNC_DESTROY_STARTED, TUNNEL_PEER_IMPORTED, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    {ASYNC_DESTROY_STARTED, TUNNEL_DISCONNECTED, TUNNEL_DESTROYING, ACTION_DESTROY_ASYNC},
    {ASYNC_DESTROY_FINISHED, TUNNEL_DESTROYING, TUNNEL_FINISHED, ACTION_DELETE_RESOURCE}};

std::ostream &operator<<(std::ostream &os, TunnelAction action) noexcept
{
    switch (action) {
        case ACTION_NONE:
            os << "ACTION_NONE";
            break;
        case ACTION_IMPORT:
            os << "ACTION_IMPORT";
            break;
        case ACTION_UNIMPORT:
            os << "ACTION_UNIMPORT";
            break;
        case ACTION_SEND_CONFIRM:
            os << "ACTION_SEND_CONFIRM";
            break;
        case ACTION_CALLBACK_2_USER:
            os << "ACTION_CALLBACK_2_USER";
            break;
        case ACTION_SEND_DISCONNECT_INFO:
            os << "ACTION_SEND_DISCONNECT_INFO";
            break;
        case ACTION_DESTROY_ASYNC:
            os << "ACTION_DESTROY_ASYNC";
            break;
        case ACTION_DELETE_RESOURCE:
            os << "ACTION_DELETE_RESOURCE";
            break;
        default:
            os << "UNKNOWN_TUNNEL_ACTION(" << static_cast<uint32_t>(action) << ")";
            break;
    }

    return os;
}

TunnelStage ClientNextStageAndAction(TunnelEvent event, TunnelStage currentStage, TunnelAction &nextAction) noexcept
{
    for (const auto &entry : clientTunnelTable) {
        if (entry.event == event && entry.currentStage == currentStage) {
            nextAction = entry.nextAction;
            return entry.nextStage;
        }
    }

    nextAction = ACTION_NONE;
    return currentStage;
}

TunnelStage ServerNextStageAndAction(TunnelEvent event, TunnelStage currentStage, TunnelAction &nextAction) noexcept
{
    for (const auto &entry : serverTunnelTable) {
        if (entry.event == event && entry.currentStage == currentStage) {
            nextAction = entry.nextAction;
            return entry.nextStage;
        }
    }

    nextAction = ACTION_NONE;
    return currentStage;
}

std::ostream &operator<<(std::ostream &os, TunnelRole role) noexcept
{
    switch (role) {
        case TUNNEL_ROLE_CLIENT:
            os << "TUNNEL_ROLE_CLIENT";
            break;
        case TUNNEL_ROLE_SERVER:
            os << "TUNNEL_ROLE_SERVER";
            break;
        case TUNNEL_ROLE_P2P:
            os << "TUNNEL_ROLE_P2P";
            break;
        default:
            os << "UNKNOWN_TUNNEL_ROLE(" << static_cast<uint32_t>(role) << ")";
            break;
    }

    return os;
}

std::ostream &operator<<(std::ostream &os, TunnelEvent event) noexcept
{
    switch (event) {
        case TCP_INFO_MSG_SENT_SUCCESS:
            os << "TCP_INFO_MSG_SENT_SUCCESS";
            break;
        case TCP_INFO_MSG_SENT_FAILED:
            os << "TCP_INFO_MSG_SENT_FAILED";
            break;
        case TCP_INFO_MSG_RECEIVED_SUCCESS:
            os << "TCP_INFO_MSG_RECEIVED_SUCCESS";
            break;
        case TCP_INFO_MSG_RECEIVE_TIMEOUT:
            os << "TCP_INFO_MSG_RECEIVE_TIMEOUT";
            break;
        case IMPORT_SUCCESS:
            os << "IMPORT_SUCCESS";
            break;
        case IMPORT_FAILED:
            os << "IMPORT_FAILED";
            break;
        case TCP_CONFIRM_MSG_SENT_SUCCESS:
            os << "TCP_CONFIRM_MSG_SENT_SUCCESS";
            break;
        case TCP_CONFIRM_MSG_SENT_FAILED:
            os << "TCP_CONFIRM_MSG_SENT_FAILED";
            break;
        case TCP_CONFIRM_MSG_RECEIVED:
            os << "TCP_CONFIRM_MSG_RECEIVED";
            break;
        case TCP_CONFIRM_MSG_RECEIVE_TIMEOUT:
            os << "TCP_CONFIRM_MSG_RECEIVE_TIMEOUT";
            break;
        case TCP_DISCONNECT_MSG_SENT_SUCCESS:
            os << "TCP_DISCONNECT_MSG_SENT_SUCCESS";
            break;
        case TCP_DISCONNECT_MSG_SENT_FAILED:
            os << "TCP_DISCONNECT_MSG_SENT_FAILED";
            break;
        case TCP_DISCONNECT_CONFIRM_MSG_RECEIVED:
            os << "TCP_DISCONNECT_CONFIRM_MSG_RECEIVED";
            break;
        case TCP_DISCONNECT_CONFIRM_MSG_RECEIVE_TIMEOUT:
            os << "TCP_DISCONNECT_CONFIRM_MSG_RECEIVE_TIMEOUT";
            break;
        case ASYNC_DESTROY_STARTED:
            os << "ASYNC_DESTROY_STARTED";
            break;
        case ASYNC_DESTROY_FINISHED:
            os << "ASYNC_DESTROY_FINISHED";
            break;
        default:
            os << "UNKNOWN_TUNNEL_EVENT(" << static_cast<uint32_t>(event) << ")";
            break;
    }

    return os;
}

} // namespace openDCC
} // namespace ock
