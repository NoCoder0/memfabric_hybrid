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
#ifndef MF_OPENDCC_HCC_INFO_TYPES_H
#define MF_OPENDCC_HCC_INFO_TYPES_H

#include "common/hcc_common_includes.h"
#include "hcc_def.h"
#include "hcc_types.h"

namespace ock {
namespace openDCC {
class JsonNode;

constexpr char HCC_INFO_KIND_VALUE[] = "openDCC.hcc.tunnel";
constexpr char HCC_INFO_KIND[] = "kind";
constexpr char HCC_INFO_VERSION[] = "version";
constexpr char HCC_INFO_TUNNEL_ID[] = "tunnel.id";
constexpr char HCC_INFO_MY_COMM_ID[] = "tunnel.my.comm.id";
constexpr char HCC_INFO_PEER_COMM_ID[] = "tunnel.peer.comm.id";
constexpr char HCC_INFO_DEVICE_TYPE[] = "tunnel.device.type";
constexpr char HCC_INFO_TUNNEL_MANY2MANY[] = "tunnel.many2many";
constexpr char HCC_INFO_TUNNEL_GENETTY_COUNT[] = "tunnel.genetty.count";
constexpr char HCC_INFO_TUNNEL_PID[] = "tunnel.my.pid";
constexpr char HCC_INFO_TUNNEL_MY_IP[] = "tunnel.my.ip";
constexpr char HCC_INFO_TUNNEL_LINKS[] = "tunnel.links";

constexpr char HCC_INFO_DISCONNECT_MY_TUNNEL_ID[] = "tunnel.disconnect.my.id";
constexpr char HCC_INFO_DISCONNECT_PEER_TUNNEL_ID[] = "tunnel.disconnect.peer.id";
constexpr char HCC_INFO_DISCONNECT_REASON[] = "tunnel.disconnect.reason";

class HccTunnelInfo {
public:
    HccTunnelInfo() = default;
    HccTunnelInfo(uint64_t myCommId, uint64_t peerCommId, uint64_t myTunnelId, uint8_t deviceType,
                  uint8_t many2many, int32_t pid, std::string ip) noexcept;

    Result Export(hcc_tunnel_info_t *info, uint32_t flags) noexcept;
    Result Import(hcc_tunnel_info_t *info, uint32_t flags) noexcept;

    ~HccTunnelInfo();

    bool AddLinkInfo(hcc_link_info_t &linkInfo) noexcept;
    const std::vector<hcc_link_info_t> &Links() const noexcept;
    std::vector<hcc_link_info_t> &Links() noexcept;

    friend std::ostream &operator<<(std::ostream &os, const HccTunnelInfo &info);

private:
    /* fields of the tunnel info which are read from the json text */
    struct TmpTunnelJsonFields {
        std::string kind;
        int64_t version = 0;
        int64_t tunnelId = 0;
        int64_t myCommId = 0;
        int64_t peerCommId = 0;
        int64_t deviceType = 0;
        int64_t many2many = 0;
        int64_t genettyCount = 0;
        int64_t pid = -1;
        std::string ip;
        std::vector<std::string> links;
    };

    static void FreeLinks(std::vector<hcc_link_info_t> &links) noexcept;
    static Result BuildTunnelJson(const HccTunnelInfo &info, JsonNode &root);
    static bool ExtractTunnelFields(JsonNode &root, TmpTunnelJsonFields &fields) noexcept;
    static bool ValidateTunnelFields(const TmpTunnelJsonFields &fields) noexcept;

private:
    uint64_t myCommId_ = INVALID_ID;         /* communicator id of mine */
    uint64_t peerCommId_ = INVALID_ID;       /* communicator id of the peer */
    uint64_t myTunnelId_ = INVALID_ID;       /* tunnel id */
    uint8_t myDeviceType_ = 0;               /* device type */
    uint8_t version_ = 1;                    /* info version */
    uint8_t many2many_ = 0;                  /* many2many or one2one */
    uint8_t genettyCount_ = 0;               /* count of genetty */
    int32_t myPId_ = -1;                     /* pid of mine */
    std::string myIp_{};                     /* ip of mine */
    std::vector<hcc_link_info_t> linksInfo_; /* links info */
    std::string kind_ = HCC_INFO_KIND_VALUE; /* kind of the tunnel info, a constant */
};

class HccTunnelCtrlInfo {
public:
    HccTunnelCtrlInfo() = default;
    HccTunnelCtrlInfo(uint64_t myCommId, uint64_t peerCommId, uint64_t myTunnelId, uint64_t peerTunnelId,
                      uint32_t reason) noexcept
        : myCommId_(myCommId), peerCommId_(peerCommId), myTunnelId_(myTunnelId), peerTunnelId_(peerTunnelId),
          reason_(reason)
    {}

    Result Export(hcc_tunnel_info_t *info, uint32_t flags) noexcept;
    Result Import(hcc_tunnel_info_t *info, uint32_t flags) noexcept;

    friend std::ostream &operator<<(std::ostream &os, const HccTunnelCtrlInfo &info);

private:
    /* fields of the tunnel disconnect info which are read from the json text */
    struct TmpTunnelCtrlJsonFields {
        int64_t version = 0;
        int64_t myCommId = 0;
        int64_t peerCommId = 0;
        int64_t myTunnelId = 0;
        int64_t peerTunnelId = 0;
        int64_t reason = 0;
    };

    static Result BuildTunnelCtrlJson(const HccTunnelCtrlInfo &info, JsonNode &root);
    static bool ExtractTunnelCtrlFields(JsonNode &root, TmpTunnelCtrlJsonFields &fields) noexcept;
    static bool ValidateTunnelCtrlFields(const TmpTunnelCtrlJsonFields &fields) noexcept;

private:
    uint64_t myCommId_ = INVALID_ID;     /* communicator id of mine */
    uint64_t peerCommId_ = INVALID_ID;   /* communicator id of the peer */
    uint64_t myTunnelId_ = INVALID_ID;   /* tunnel id of mine */
    uint64_t peerTunnelId_ = INVALID_ID; /* tunnel id of the peer */
    uint32_t reason_ = 0;                /* disconnect reason */
    uint8_t version_ = 1;                /* info version */
};

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_INFO_TYPES_H
