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
#ifndef MF_OPENDCC_HCC_TYPES_TUNNEL_H
#define MF_OPENDCC_HCC_TYPES_TUNNEL_H

#include "hcc_types.h"
#include "common/hcc_common_includes.h"

namespace ock {
namespace openDCC {

/**
 * @brief Creation options of a tunnel, reserved for future extensions.
 */
struct HccTunnelOptions {
    bool post_wr_for_write_imm = false;  /* post wr for write_with_imm or not */
    uint32_t tunnel_service_level = 0;   /* service level of tunnel */
    uint32_t tunnel_sq_depth = 1024;     /* depth of send queue */
    uint32_t tunnel_rq_depth = 2048;     /* depth of receive queue */
    uint16_t tunnel_timeout_factor = 0;  /* request timeout factor */
    uint16_t links_count_per_tunnel = 1; /* links count per tunnel */
    uint32_t flags = 0;                  /* options flags, reserved for now */
};

/**
 * @brief Stage of a tunnel, which describes the progress from creation to established or disconnected.
 */
enum TunnelStage : uint8_t {
    TUNNEL_UNKNOWN = 0,   /* initial stage, nothing is created */
    TUNNEL_INITED,        /* local resources created */
    TUNNEL_INFO_SENT,     /* local tunnel info sent to the peer */
    TUNNEL_INFO_RECEIVED, /* peer tunnel info received */
    TUNNEL_PEER_IMPORTED, /* peer tunnel info imported */
    TUNNEL_CONFIRM_SENT,  /* confirm sent to the peer */
    TUNNEL_ESTABLISHED,   /* handshake completed, tunnel is ready */
    TUNNEL_DISCONNECTING, /* disconnect handshake in progress */
    TUNNEL_DISCONNECTED,  /* disconnect handshake completed */
    TUNNEL_DESTROYING,    /* resources are being released */
    TUNNEL_FINISHED,      /* end stage, tunnel can be released */
};

/**
 * @brief Events which drive the tunnel stage transitions.
 */
enum TunnelEvent : uint16_t {
    TCP_INFO_MSG_SENT_SUCCESS,                  /* handshake message sent to the peer */
    TCP_INFO_MSG_SENT_FAILED,                   /* handshake message send failed */
    TCP_INFO_MSG_RECEIVED_SUCCESS,              /* handshake message received from the peer */
    TCP_INFO_MSG_RECEIVE_TIMEOUT,               /* handshake message receive timed out */
    IMPORT_SUCCESS,                             /* peer link info imported */
    IMPORT_FAILED,                              /* peer link info import failed */
    TCP_CONFIRM_MSG_SENT_SUCCESS,               /* confirm message sent to the peer */
    TCP_CONFIRM_MSG_SENT_FAILED,                /* confirm message send failed */
    TCP_CONFIRM_MSG_RECEIVED,                   /* peer confirm message received */
    TCP_CONFIRM_MSG_RECEIVE_TIMEOUT,            /* peer confirm message timed out */
    TCP_DISCONNECT_MSG_SENT_SUCCESS,            /* disconnect message sent to the peer */
    TCP_DISCONNECT_MSG_SENT_FAILED,             /* disconnect message send failed */
    TCP_DISCONNECT_CONFIRM_MSG_RECEIVED,        /* peer disconnect confirm received */
    TCP_DISCONNECT_CONFIRM_MSG_RECEIVE_TIMEOUT, /* peer disconnect confirm timed out */
    ASYNC_DESTROY_STARTED,                      /* asynchronous destroy started */
    ASYNC_DESTROY_FINISHED,                     /* asynchronous destroy finished */

    TUNNEL_EVENT_COUNT /* event count, not a real event */
};

enum TunnelAction {
    ACTION_NONE = 0,
    ACTION_IMPORT,
    ACTION_UNIMPORT,
    ACTION_SEND_CONFIRM,
    ACTION_CALLBACK_2_USER,
    ACTION_SEND_DISCONNECT_INFO,
    ACTION_DESTROY_ASYNC,
    ACTION_DELETE_RESOURCE,
};

/* role of the tunnel, selects the client or server transition table */
enum TunnelRole : uint8_t {
    TUNNEL_ROLE_CLIENT = 0,
    TUNNEL_ROLE_SERVER,
    TUNNEL_ROLE_P2P,
};

std::ostream &operator<<(std::ostream &os, TunnelStage stage) noexcept;
std::ostream &operator<<(std::ostream &os, TunnelRole role) noexcept;
std::ostream &operator<<(std::ostream &os, TunnelEvent event) noexcept;
std::ostream &operator<<(std::ostream &os, TunnelAction action) noexcept;

/**
 * @brief Look up the next tunnel stage for the given event and current stage
 *
 * @param event            [in] tunnel event
 * @param currentStage     [in] current stage of the tunnel
 * @param nextAction       [out] action of the transition, ACTION_NONE when the event is not allowed
 * @return next stage, currentStage is returned when the event is not allowed in currentStage
 */
TunnelStage ClientNextStageAndAction(TunnelEvent event, TunnelStage currentStage, TunnelAction &nextAction) noexcept;
/* look up the next stage/action of the server tunnel transition table */
TunnelStage ServerNextStageAndAction(TunnelEvent event, TunnelStage currentStage, TunnelAction &nextAction) noexcept;

class HccTunnel : public Referable {
public:
    HccTunnel() noexcept;
    ~HccTunnel() override = default;

    virtual Result Init(const HccTunnelOptions &options) = 0;
    virtual void UnInit(uint32_t flags) = 0;

    virtual Result ExportLinkInfo(uint32_t flags, hcc_tunnel_info_t *info) noexcept = 0;
    virtual Result ImportLinkInfo(uint32_t flags, hcc_tunnel_info_t *info) noexcept = 0;

    virtual Result BatchPost(hcc_batch_op_data_t *op_data, uint32_t batchSize, hcc_batch_op_options_t *options) = 0;

    virtual HccCommunicatorPtr Communicator() const noexcept = 0;

    uint64_t Id() const noexcept;
    TunnelStage Stage() const noexcept;
    /* set the stage and return the previous one */
    TunnelStage Stage(TunnelStage newStage) const noexcept;

protected:
    uint64_t id_ = INVALID_ID;                                      /* id of tunnel */
    mutable std::atomic<TunnelStage> tunnelStage_ = TUNNEL_UNKNOWN; /* stage of tunnel */

private:
    static std::atomic<uint64_t> TUNNEL_NEXT_ID;
};
using HccTunnelPtr = Ref<HccTunnel>;

ALWAYS_INLINE HccTunnel::HccTunnel() noexcept : id_(TUNNEL_NEXT_ID.fetch_add(1, std::memory_order_relaxed)) {}

ALWAYS_INLINE uint64_t HccTunnel::Id() const noexcept
{
    return id_;
}

ALWAYS_INLINE TunnelStage HccTunnel::Stage() const noexcept
{
    return tunnelStage_.load(std::memory_order_acquire);
}

ALWAYS_INLINE TunnelStage HccTunnel::Stage(TunnelStage newStage) const noexcept
{
    return tunnelStage_.exchange(newStage, std::memory_order_acq_rel);
}

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_TYPES_TUNNEL_H
