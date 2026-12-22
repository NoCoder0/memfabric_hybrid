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
#include "genetty_verbs_info.h"

#include <arpa/inet.h>

#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "common/genetty_base64.h"
#include "common/genetty_json.h"
#include "genetty_types.h"

namespace ock {
namespace openDCC {
namespace verbs {
namespace {
std::string FormatGid(const uint8_t *gid)
{
    char buf[INET6_ADDRSTRLEN] = {};
    if (inet_ntop(AF_INET6, gid, buf, sizeof(buf)) == nullptr) {
        return "invalid";
    }

    return buf;
}

/* decode the gid from base64 text, the text must carry exactly ROCE_GID_LEN bytes */
Result DecodeGid(const std::string &text, uint32_t qpn, uint8_t *gid) noexcept
{
    if (text.size() != Base64::EncodedLength(HOST_ROCE_GID_LEN)) {
        GEN_LOG_ERROR("Decode gid failed, as text length(" << text.size() << ") is invalid, qpn(" << qpn << ")");
        return GEN_INVALID_PARAM;
    }

    if (Base64::Decode(text, gid, HOST_ROCE_GID_LEN) != GEN_OK) {
        GEN_LOG_ERROR("Decode gid failed, as base64 decode failed, qpn(" << qpn << ")");
        return GEN_INVALID_PARAM;
    }

    return GEN_OK;
}
} // namespace

Result VerbsLinkInfo::BuildVerbsJson(const VerbsLinkInfo &info, JsonNode &root)
{
    std::string gidText;
    if (Base64::Encode(info.Gid(), HOST_ROCE_GID_LEN, gidText) != GEN_OK ||
        gidText.size() != Base64::EncodedLength(HOST_ROCE_GID_LEN)) {
        GEN_LOG_ERROR("Export verbs info failed, as encode gid failed");
        return GEN_ERROR;
    }

    bool ok = root.PutChildString(GEN_INFO_KIND, info.Kind()) &&
              root.PutChildInt64(GEN_INFO_VERSION, static_cast<int64_t>(info.Version())) &&
              root.PutChildString(GEN_INFO_LINK_TYPE, GenettyTypeStr(info.Type())) &&
              root.PutChildString(GEN_INFO_LINK_VENDOR, VendorTypeStr(info.Vendor())) &&
              root.PutChildInt64(GEN_INFO_LINK_ID, static_cast<int64_t>(info.Id())) &&
              root.PutChildInt64(GEN_INFO_LINK_DEVICE_ID, static_cast<int64_t>(info.DeviceId())) &&
              root.PutChildInt64(VERBS_INFO_QP_QPN, static_cast<int64_t>(info.Qpn())) &&
              root.PutChildInt64(VERBS_INFO_QP_LID, static_cast<int64_t>(info.Lid())) &&
              root.PutChildInt64(VERBS_INFO_QP_PORT, static_cast<int64_t>(info.PortNum())) &&
              root.PutChildString(VERBS_INFO_QP_GID, gidText) &&
              root.PutChildInt64(VERBS_INFO_QP_SQ_DEPTH, static_cast<int64_t>(info.SqDepth())) &&
              root.PutChildInt64(VERBS_INFO_QP_RQ_DEPTH, static_cast<int64_t>(info.RqDepth()));
    if (!ok) {
        GEN_LOG_ERROR("Export verbs info failed, as put json fields failed, qpn(" << info.Qpn() << ")");
        return GEN_ERROR;
    }

    return GEN_OK;
}

bool VerbsLinkInfo::ExtractVerbsFields(JsonNode &root, TmpVerbsJsonFields &fields) noexcept
{
    std::string typeText;
    std::string vendorText;
    bool ok =
        root.GetChildString(GEN_INFO_KIND, fields.kind) && root.GetChildInt64(GEN_INFO_VERSION, fields.version) &&
        root.GetChildString(GEN_INFO_LINK_TYPE, typeText) && root.GetChildString(GEN_INFO_LINK_VENDOR, vendorText) &&
        root.GetChildInt64(GEN_INFO_LINK_ID, fields.id) &&
        root.GetChildInt64(GEN_INFO_LINK_DEVICE_ID, fields.deviceId) &&
        root.GetChildInt64(VERBS_INFO_QP_QPN, fields.qpn) &&
        root.GetChildInt64(VERBS_INFO_QP_LID, fields.lid) && root.GetChildInt64(VERBS_INFO_QP_PORT, fields.port) &&
        root.GetChildString(VERBS_INFO_QP_GID, fields.gid) &&
        root.GetChildInt64(VERBS_INFO_QP_SQ_DEPTH, fields.sqDepth) &&
        root.GetChildInt64(VERBS_INFO_QP_RQ_DEPTH, fields.rqDepth);
    if (!ok) {
        return false;
    }

    if (!GenettyTypeFromStr(typeText, fields.type) || !VendorTypeFromStr(vendorText, fields.vendor)) {
        GEN_LOG_ERROR("Import verbs info failed, as type(" << typeText << ") or vendor(" << vendorText
                                                           << ") is invalid");
        return false;
    }

    return true;
}

bool VerbsLinkInfo::ValidateVerbsFields(const TmpVerbsJsonFields &fields) noexcept
{
    if (fields.kind != GEN_INFO_LINK_KIND_VALUE) {
        GEN_LOG_ERROR("Import verbs info failed, as kind(" << fields.kind << ") is invalid, expect("
                                                           << GEN_INFO_LINK_KIND_VALUE << ")");
        return false;
    }
    if (fields.version < 0 || fields.version > UINT16_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as version(" << fields.version << ") is out of range");
        return false;
    }
    if (fields.id < 0 || fields.id > UINT32_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as id(" << fields.id << ") is out of range");
        return false;
    }
    if (fields.deviceId < 0 || fields.deviceId > UINT16_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as device id(" << fields.deviceId << ") is out of range");
        return false;
    }
    if (fields.qpn < 0 || fields.qpn > UINT32_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as qpn(" << fields.qpn << ") is out of range");
        return false;
    }
    if (fields.lid < 0 || fields.lid > UINT16_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as lid(" << fields.lid << ") is out of range");
        return false;
    }
    if (fields.port < 0 || fields.port > UINT8_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as port(" << fields.port << ") is out of range");
        return false;
    }
    if (fields.sqDepth < 0 || fields.sqDepth > UINT32_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as sq depth(" << fields.sqDepth << ") is out of range");
        return false;
    }
    if (fields.rqDepth < 0 || fields.rqDepth > UINT32_MAX) {
        GEN_LOG_ERROR("Import verbs info failed, as rq depth(" << fields.rqDepth << ") is out of range");
        return false;
    }

    return true;
}

Result VerbsLinkInfo::Export(genetty_link_info_t *info, uint32_t flags) noexcept
{
    /* step1: check the parameters */
    GEN_ASSERT_MSG_RETURN(info != nullptr, "Invalid param, info is null", GEN_INVALID_PARAM);
    (void)flags;

    /* step2: build the json object of the verbs link info */
    JsonNode root;
    auto result = BuildVerbsJson(*this, root);
    if (result != GEN_OK) {
        return result;
    }

    /* step3: serialize the json object to text */
    std::ostringstream stream;
    auto error = root.Serialize(stream);
    if (!error.empty()) {
        GEN_LOG_ERROR("Export verbs info failed, as serialize json failed(" << error << "), qpn(" << Qpn() << ")");
        return GEN_ERROR;
    }

    /* step4: copy the text into the output, the buffer is allocated here */
    const std::string text = stream.str();
    auto buffer = static_cast<char *>(malloc(text.size() + 1));
    if (buffer == nullptr) {
        GEN_LOG_ERROR("Export verbs info failed, as malloc " << text.size() << " bytes failed, qpn(" << Qpn() << ")");
        return GEN_MALLOC_FAILED;
    }

    (void)memcpy(buffer, text.data(), text.size());
    buffer[text.size()] = '\0';
    info->data = buffer;
    info->length = static_cast<uint32_t>(text.size());

    GEN_LOG_DEBUG("Export info finished successfully, " << *this);
    return GEN_OK;
}

Result VerbsLinkInfo::Import(genetty_link_info_t *info, uint32_t flags) noexcept
{
    /* step1: check the parameters */
    if (info == nullptr || info->data == nullptr || info->length == 0) {
        GEN_LOG_ERROR("Import verbs exchange info failed, as info or its data is invalid");
        return GEN_INVALID_PARAM;
    }
    (void)flags;

    /* step2: parse the json text */
    JsonNode root;
    auto error = JsonNode::Deserialize(root, std::string(info->data, info->length));
    if (!error.empty()) {
        GEN_LOG_ERROR("Import verbs exchange info failed, as parse json failed(" << error << "), length("
                                                                                 << info->length << ")");
        return GEN_INVALID_PARAM;
    }

    /* step3: extract and validate the fields */
    TmpVerbsJsonFields fields{};
    if (!ExtractVerbsFields(root, fields) || !ValidateVerbsFields(fields)) {
        return GEN_INVALID_PARAM;
    }

    /* step4: decode the gid from base64 text */
    uint8_t gid[HOST_ROCE_GID_LEN] = {};
    if (DecodeGid(fields.gid, static_cast<uint32_t>(fields.qpn), gid) != GEN_OK) {
        GEN_LOG_ERROR("Import verbs exchange info failed, as decode gid failed, qpn(" << fields.qpn << ")");
        return GEN_INVALID_PARAM;
    }

    /* step5: assign the member variables only when all of them are valid */
    Version(static_cast<uint16_t>(fields.version));
    Type(fields.type);
    Vendor(fields.vendor);
    Id(static_cast<uint32_t>(fields.id));
    DeviceId(static_cast<uint16_t>(fields.deviceId));
    Qpn(static_cast<uint32_t>(fields.qpn));
    Lid(static_cast<uint16_t>(fields.lid));
    PortNum(static_cast<uint8_t>(fields.port));
    SqDepth(static_cast<uint32_t>(fields.sqDepth));
    RqDepth(static_cast<uint32_t>(fields.rqDepth));
    Gid(gid);

    GEN_LOG_DEBUG("Import verbs exchange info finished, " << *this);
    return GEN_OK;
}

std::ostream &operator<<(std::ostream &os, const VerbsLinkInfo &info)
{
    os << "verbs exchange info [version: " << info.Version() << ", device id: " << info.DeviceId()
       << ", qpn: " << info.Qpn() << ", lid: " << info.Lid()
       << ", port: " << static_cast<uint32_t>(info.PortNum()) << ", sq depth: " << info.SqDepth()
       << ", rq depth: " << info.RqDepth() << ", gid: " << FormatGid(info.Gid()) << "]";
    return os;
}
} // namespace verbs
} // namespace openDCC
} // namespace ock
