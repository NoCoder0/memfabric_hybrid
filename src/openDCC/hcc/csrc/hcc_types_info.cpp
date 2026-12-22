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
#include "hcc_types_info.h"

#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "common/genetty_json.h"

namespace ock {
namespace openDCC {

HccTunnelInfo::HccTunnelInfo(uint64_t myCommId, uint64_t peerCommId, uint64_t myTunnelId, uint8_t deviceType,
                             uint8_t many2many, int32_t pid, std::string ip) noexcept
    : myCommId_(myCommId), peerCommId_(peerCommId), myTunnelId_(myTunnelId), myDeviceType_(deviceType),
      many2many_(many2many), myPId_(pid), myIp_(std::move(ip))
{}

const std::vector<hcc_link_info_t> &HccTunnelInfo::Links() const noexcept
{
    return linksInfo_;
}

std::vector<hcc_link_info_t> &HccTunnelInfo::Links() noexcept
{
    return linksInfo_;
}

void HccTunnelInfo::FreeLinks(std::vector<hcc_link_info_t> &links) noexcept
{
    for (auto &link : links) {
        free(link.data);
        link.data = nullptr;
        link.length = 0;
    }
    links.clear();
}

HccTunnelInfo::~HccTunnelInfo()
{
    FreeLinks(linksInfo_);
}

bool HccTunnelInfo::AddLinkInfo(hcc_link_info_t &linkInfo) noexcept
{
    /* step1: verify existing genetty count */
    if (linksInfo_.size() >= UINT8_MAX) {
        HCC_LOG_ERROR("Add link info failed as link count(" << linksInfo_.size() << ") reaches the upper limit");
        return false;
    }

    /* step2: check link info is valid, return false if data is null or length is 0 */
    if (linkInfo.data == nullptr || linkInfo.length == 0) {
        HCC_LOG_ERROR("Add link info failed as link data(" << linkInfo.data << ") or length(" << linkInfo.length
                                                           << ") is invalid");
        return false;
    }

    /* step3: do deep copy */
    auto *data = static_cast<char *>(malloc(linkInfo.length));
    if (data == nullptr) {
        HCC_LOG_ERROR("Add link info failed as malloc " << linkInfo.length << " bytes failed");
        return false;
    }

    (void)memcpy(data, linkInfo.data, linkInfo.length);
    hcc_link_info_t copy{data, linkInfo.length};

    /* step4: push to vector */
    linksInfo_.push_back(copy);
    genettyCount_ = static_cast<uint8_t>(linksInfo_.size());
    return true;
}

Result HccTunnelInfo::BuildTunnelJson(const HccTunnelInfo &info, JsonNode &root)
{
    std::vector<JsonNode> links;
    links.reserve(info.linksInfo_.size());
    for (size_t i = 0; i < info.linksInfo_.size(); ++i) {
        const auto &link = info.linksInfo_[i];
        if (link.data == nullptr || link.length == 0) {
            HCC_LOG_ERROR("Export tunnel info failed, as link info is empty, index(" << i << ")");
            return GEN_INVALID_PARAM;
        }

        JsonNode node;
        const std::string text(link.data, link.length);
        auto error = JsonNode::Deserialize(node, text);
        if (!error.empty() || !node.IsObject()) {
            HCC_LOG_ERROR("Export tunnel info failed, as link info is invalid(" << error << "), index(" << i
                                                                                << "), length(" << link.length
                                                                                << ")");
            return GEN_INVALID_PARAM;
        }
        links.push_back(std::move(node));
    }

    bool ok = root.PutChildString(HCC_INFO_KIND, info.kind_) &&
              root.PutChildInt64(HCC_INFO_VERSION, info.version_) &&
              root.PutChildInt64(HCC_INFO_TUNNEL_ID, static_cast<int64_t>(info.myTunnelId_)) &&
              root.PutChildInt64(HCC_INFO_MY_COMM_ID, static_cast<int64_t>(info.myCommId_)) &&
              root.PutChildInt64(HCC_INFO_PEER_COMM_ID, static_cast<int64_t>(info.peerCommId_)) &&
              root.PutChildInt64(HCC_INFO_DEVICE_TYPE, info.myDeviceType_) &&
              root.PutChildInt64(HCC_INFO_TUNNEL_MANY2MANY, info.many2many_) &&
              root.PutChildInt64(HCC_INFO_TUNNEL_GENETTY_COUNT, info.genettyCount_) &&
              root.PutChildInt64(HCC_INFO_TUNNEL_PID, info.myPId_) &&
              root.PutChildString(HCC_INFO_TUNNEL_MY_IP, info.myIp_) &&
              root.PutChildArray(HCC_INFO_TUNNEL_LINKS, std::move(links));
    if (!ok) {
        HCC_LOG_ERROR("Export tunnel info failed, as put json fields failed, tunnel id(" << info.myTunnelId_ << ")");
        return GEN_ERROR;
    }

    return GEN_OK;
}

bool HccTunnelInfo::ExtractTunnelFields(JsonNode &root, TmpTunnelJsonFields &fields) noexcept
{
    bool ok = root.GetChildString(HCC_INFO_KIND, fields.kind) &&
              root.GetChildInt64(HCC_INFO_VERSION, fields.version) &&
              root.GetChildInt64(HCC_INFO_TUNNEL_ID, fields.tunnelId) &&
              root.GetChildInt64(HCC_INFO_MY_COMM_ID, fields.myCommId) &&
              root.GetChildInt64(HCC_INFO_PEER_COMM_ID, fields.peerCommId) &&
              root.GetChildInt64(HCC_INFO_DEVICE_TYPE, fields.deviceType) &&
              root.GetChildInt64(HCC_INFO_TUNNEL_MANY2MANY, fields.many2many) &&
              root.GetChildInt64(HCC_INFO_TUNNEL_GENETTY_COUNT, fields.genettyCount) &&
              root.GetChildInt64(HCC_INFO_TUNNEL_PID, fields.pid) &&
              root.GetChildString(HCC_INFO_TUNNEL_MY_IP, fields.ip);
    if (!ok) {
        HCC_LOG_ERROR("Import tunnel info failed, as get json fields failed");
        return false;
    }

    std::vector<JsonNode> *links = nullptr;
    if (!root.GetChildArray(HCC_INFO_TUNNEL_LINKS, links) || links == nullptr) {
        HCC_LOG_ERROR("Import tunnel info failed, as links is missing or not an array");
        return false;
    }

    for (auto &link : *links) {
        if (!link.IsObject()) {
            HCC_LOG_ERROR("Import tunnel info failed, as link info is not an object");
            return false;
        }

        std::ostringstream stream;
        auto error = link.Serialize(stream);
        if (!error.empty()) {
            HCC_LOG_ERROR("Import tunnel info failed, as serialize link info failed(" << error << ")");
            return false;
        }
        fields.links.push_back(stream.str());
    }

    return true;
}

bool HccTunnelInfo::ValidateTunnelFields(const TmpTunnelJsonFields &fields) noexcept
{
    if (fields.kind != HCC_INFO_KIND_VALUE) {
        HCC_LOG_ERROR("Import tunnel info failed, as kind(" << fields.kind << ") is invalid, expect("
                                                            << HCC_INFO_KIND_VALUE << ")");
        return false;
    }
    if (fields.version < 0 || fields.version > UINT8_MAX) {
        HCC_LOG_ERROR("Import tunnel info failed, as version(" << fields.version << ") is out of range");
        return false;
    }
    if (fields.deviceType < 0 || fields.deviceType > UINT8_MAX || fields.many2many < 0 ||
        fields.many2many > UINT8_MAX || fields.genettyCount < 0 || fields.genettyCount > UINT8_MAX) {
        HCC_LOG_ERROR("Import tunnel info failed, as device type(" << fields.deviceType << "), many2many("
                                                                   << fields.many2many << ") or genetty count("
                                                                   << fields.genettyCount << ") is out of range");
        return false;
    }
    if (fields.pid < INT32_MIN || fields.pid > INT32_MAX) {
        HCC_LOG_ERROR("Import tunnel info failed, as pid(" << fields.pid << ") is out of range");
        return false;
    }
    if (fields.links.size() != static_cast<size_t>(fields.genettyCount)) {
        HCC_LOG_ERROR("Import tunnel info failed, as link count("
                      << fields.links.size() << ") does not match genetty count(" << fields.genettyCount << ")");
        return false;
    }

    return true;
}

Result HccTunnelInfo::Export(hcc_tunnel_info_t *info, uint32_t flags) noexcept
{
    (void)flags;
    HCC_ASSERT_MSG_RETURN(info != nullptr, "Invalid param, info is null", GEN_INVALID_PARAM);

    if (linksInfo_.size() != genettyCount_) {
        HCC_LOG_ERROR("Export tunnel info failed, as link count("
                      << linksInfo_.size() << ") does not match genetty count(" << static_cast<uint32_t>(genettyCount_)
                      << ")");
        return GEN_INVALID_PARAM;
    }

    JsonNode root;
    Result result = BuildTunnelJson(*this, root);
    if (result != GEN_OK) {
        return result;
    }

    std::ostringstream stream;
    auto error = root.Serialize(stream);
    if (!error.empty()) {
        HCC_LOG_ERROR("Export tunnel info failed, as serialize json failed(" << error << "), tunnel id(" << myTunnelId_
                                                                             << ")");
        return GEN_ERROR;
    }

    const std::string text = stream.str();
    auto *buffer = static_cast<char *>(malloc(text.size() + 1));
    if (buffer == nullptr) {
        HCC_LOG_ERROR("Export tunnel info failed, as malloc " << text.size() << " bytes failed, tunnel id("
                                                              << myTunnelId_ << ")");
        return GEN_MALLOC_FAILED;
    }

    (void)memcpy(buffer, text.data(), text.size());
    buffer[text.size()] = '\0';
    info->data = buffer;
    info->length = static_cast<uint32_t>(text.size());

    HCC_LOG_DEBUG("Export tunnel info finished, tunnel id(" << myTunnelId_ << ")");
    return GEN_OK;
}

Result HccTunnelInfo::Import(hcc_tunnel_info_t *info, uint32_t flags) noexcept
{
    (void)flags;
    HCC_ASSERT_MSG_RETURN(info != nullptr, "Invalid param, info is null", GEN_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(info->data != nullptr, "Invalid param, info data is null", GEN_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(info->length != 0, "Invalid param, info length is 0", GEN_INVALID_PARAM);

    JsonNode root;
    auto error = JsonNode::Deserialize(root, std::string(info->data, info->length));
    if (!error.empty()) {
        HCC_LOG_ERROR("Import tunnel info failed, as parse json failed(" << error << "), length(" << info->length
                                                                         << ")");
        return GEN_INVALID_PARAM;
    }

    TmpTunnelJsonFields fields{};
    if (!ExtractTunnelFields(root, fields) || !ValidateTunnelFields(fields)) {
        return GEN_INVALID_PARAM;
    }

    std::vector<hcc_link_info_t> links;
    links.reserve(fields.links.size());
    for (size_t i = 0; i < fields.links.size(); ++i) {
        hcc_link_info_t link{};
        if (!fields.links[i].empty()) {
            if (fields.links[i].size() > UINT32_MAX) {
                HCC_LOG_ERROR("Import tunnel info failed, as link info length("
                              << fields.links[i].size() << ") is out of range, index(" << i << ")");
                FreeLinks(links);
                return GEN_INVALID_PARAM;
            }

            auto *data = static_cast<char *>(malloc(fields.links[i].size()));
            if (data == nullptr) {
                HCC_LOG_ERROR("Import tunnel info failed, as malloc " << fields.links[i].size()
                                                                      << " bytes failed, index(" << i << ")");
                FreeLinks(links);
                return GEN_MALLOC_FAILED;
            }

            (void)memcpy(data, fields.links[i].data(), fields.links[i].size());
            link.data = data;
            link.length = static_cast<uint32_t>(fields.links[i].size());
        }

        links.push_back(link);
    }

    FreeLinks(linksInfo_);
    linksInfo_ = std::move(links);
    version_ = static_cast<uint8_t>(fields.version);
    myTunnelId_ = static_cast<uint64_t>(fields.tunnelId);
    myCommId_ = static_cast<uint64_t>(fields.myCommId);
    peerCommId_ = static_cast<uint64_t>(fields.peerCommId);
    myDeviceType_ = static_cast<uint8_t>(fields.deviceType);
    many2many_ = static_cast<uint8_t>(fields.many2many);
    genettyCount_ = static_cast<uint8_t>(fields.genettyCount);
    myPId_ = static_cast<int32_t>(fields.pid);
    myIp_ = fields.ip;

    HCC_LOG_DEBUG("Import tunnel info finished, tunnel id(" << myTunnelId_ << "), genetty count("
                                                            << static_cast<uint32_t>(genettyCount_) << ")");
    return GEN_OK;
}

Result HccTunnelCtrlInfo::BuildTunnelCtrlJson(const HccTunnelCtrlInfo &info, JsonNode &root)
{
    bool ok = root.PutChildInt64(HCC_INFO_VERSION, info.version_) &&
              root.PutChildInt64(HCC_INFO_MY_COMM_ID, static_cast<int64_t>(info.myCommId_)) &&
              root.PutChildInt64(HCC_INFO_PEER_COMM_ID, static_cast<int64_t>(info.peerCommId_)) &&
              root.PutChildInt64(HCC_INFO_DISCONNECT_MY_TUNNEL_ID, static_cast<int64_t>(info.myTunnelId_)) &&
              root.PutChildInt64(HCC_INFO_DISCONNECT_PEER_TUNNEL_ID,
                                 static_cast<int64_t>(info.peerTunnelId_)) &&
              root.PutChildInt64(HCC_INFO_DISCONNECT_REASON, info.reason_);
    if (!ok) {
        HCC_LOG_ERROR("Export tunnel disconnect info failed, as put json fields failed, tunnel id(" << info.myTunnelId_
                                                                                                    << ")");
        return GEN_ERROR;
    }

    return GEN_OK;
}

bool HccTunnelCtrlInfo::ExtractTunnelCtrlFields(JsonNode &root, TmpTunnelCtrlJsonFields &fields) noexcept
{
    bool ok = root.GetChildInt64(HCC_INFO_VERSION, fields.version) &&
              root.GetChildInt64(HCC_INFO_MY_COMM_ID, fields.myCommId) &&
              root.GetChildInt64(HCC_INFO_PEER_COMM_ID, fields.peerCommId) &&
              root.GetChildInt64(HCC_INFO_DISCONNECT_MY_TUNNEL_ID, fields.myTunnelId) &&
              root.GetChildInt64(HCC_INFO_DISCONNECT_PEER_TUNNEL_ID, fields.peerTunnelId) &&
              root.GetChildInt64(HCC_INFO_DISCONNECT_REASON, fields.reason);
    if (!ok) {
        HCC_LOG_ERROR("Import tunnel disconnect info failed, as get json fields failed, my comm id("
                      << fields.myCommId << "), my tunnel id(" << fields.myTunnelId << ")");
        return false;
    }

    return true;
}

bool HccTunnelCtrlInfo::ValidateTunnelCtrlFields(const TmpTunnelCtrlJsonFields &fields) noexcept
{
    if (fields.version < 0 || fields.version > UINT8_MAX) {
        HCC_LOG_ERROR("Import tunnel disconnect info failed, as version(" << fields.version << ") is out of range");
        return false;
    }
    if (fields.reason < 0 || fields.reason > UINT32_MAX) {
        HCC_LOG_ERROR("Import tunnel disconnect info failed, as reason(" << fields.reason << ") is out of range");
        return false;
    }

    return true;
}

Result HccTunnelCtrlInfo::Export(hcc_tunnel_info_t *info, uint32_t flags) noexcept
{
    (void)flags;
    HCC_ASSERT_MSG_RETURN(info != nullptr, "Invalid param, info is null", GEN_INVALID_PARAM);

    JsonNode root;
    Result result = BuildTunnelCtrlJson(*this, root);
    if (result != GEN_OK) {
        return result;
    }

    std::ostringstream stream;
    auto error = root.Serialize(stream);
    if (!error.empty()) {
        HCC_LOG_ERROR("Export tunnel disconnect info failed, as serialize json failed(" << error << "), tunnel id("
                                                                                        << myTunnelId_ << ")");
        return GEN_ERROR;
    }

    const std::string text = stream.str();
    auto *buffer = static_cast<char *>(malloc(text.size() + 1));
    if (UNLIKELY(buffer == nullptr)) {
        HCC_LOG_ERROR("Export tunnel disconnect info failed, as malloc " << text.size() << " bytes failed, tunnel id("
                                                                         << myTunnelId_ << ")");
        return GEN_MALLOC_FAILED;
    }

    (void)memcpy(buffer, text.data(), text.size());
    buffer[text.size()] = '\0';
    info->data = buffer;
    info->length = static_cast<uint32_t>(text.size());

    HCC_LOG_DEBUG("Export tunnel disconnect info finished, tunnel id(" << myTunnelId_ << ")");
    return GEN_OK;
}

Result HccTunnelCtrlInfo::Import(hcc_tunnel_info_t *info, uint32_t flags) noexcept
{
    (void)flags;
    HCC_ASSERT_MSG_RETURN(info != nullptr, "Invalid param, info is null", GEN_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(info->data != nullptr, "Invalid param, info data is null", GEN_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(info->length != 0, "Invalid param, info length is 0", GEN_INVALID_PARAM);

    JsonNode root;
    auto error = JsonNode::Deserialize(root, std::string(info->data, info->length));
    if (!error.empty()) {
        HCC_LOG_ERROR("Import tunnel disconnect info failed, as parse json failed(" << error << "), length("
                                                                                    << info->length << ")");
        return GEN_INVALID_PARAM;
    }

    TmpTunnelCtrlJsonFields fields{};
    if (!ExtractTunnelCtrlFields(root, fields) || !ValidateTunnelCtrlFields(fields)) {
        return GEN_INVALID_PARAM;
    }

    version_ = static_cast<uint8_t>(fields.version);
    myCommId_ = static_cast<uint64_t>(fields.myCommId);
    peerCommId_ = static_cast<uint64_t>(fields.peerCommId);
    myTunnelId_ = static_cast<uint64_t>(fields.myTunnelId);
    peerTunnelId_ = static_cast<uint64_t>(fields.peerTunnelId);
    reason_ = static_cast<uint32_t>(fields.reason);

    HCC_LOG_DEBUG("Import tunnel disconnect info finished, tunnel id(" << myTunnelId_ << ")");
    return GEN_OK;
}

std::ostream &operator<<(std::ostream &os, const HccTunnelInfo &info)
{
    os << "hcc tunnel info [version: " << static_cast<uint32_t>(info.version_) << ", tunnel id: " << info.myTunnelId_
       << ", device type: " << static_cast<uint32_t>(info.myDeviceType_)
       << ", many2many: " << static_cast<uint32_t>(info.many2many_)
       << ", genetty count: " << static_cast<uint32_t>(info.genettyCount_)
       << ", pid: " << info.myPId_ << ", ip: " << info.myIp_ << ", links: [";

    uint32_t index = 0;
    for (auto &link : info.linksInfo_) {
        if (index != 0) {
            os << ", ";
        }
        std::string data = link.data != nullptr ? std::string(link.data, link.length) : std::string();
        os << "link[" << index << "](length: " << link.length << ", data: " << data << ")";
        ++index;
    }

    os << "]]";
    return os;
}
std::ostream &operator<<(std::ostream &os, const HccTunnelCtrlInfo &info)
{
    os << "hcc tunnel disconnect info [my comm id: " << info.myCommId_ << ", peer comm id: " << info.peerCommId_
       << ", my tunnel id: " << info.myTunnelId_ << ", peer tunnel id: " << info.peerTunnelId_
       << ", reason: " << info.reason_ << "]";
    return os;
}

} // namespace openDCC
} // namespace ock
