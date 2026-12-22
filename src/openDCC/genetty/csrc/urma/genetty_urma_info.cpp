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
#include "genetty_urma_info.h"

#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "common/genetty_base64.h"
#include "common/genetty_json.h"
#include "genetty_types.h"

namespace ock {
namespace openDCC {
namespace urma {
namespace {
/* decode the eid from base64 text, the text must carry exactly one urma_eid_t */
Result DecodeEid(const std::string &text, uint32_t jettyId, uint8_t *eid) noexcept
{
    if (text.size() != Base64::EncodedLength(sizeof(urma_eid_t))) {
        GEN_LOG_ERROR("Decode eid failed, as text length(" << text.size() << ") is invalid, jetty id(" << jettyId
                                                           << ")");
        return GEN_INVALID_PARAM;
    }

    if (Base64::Decode(text, eid, sizeof(urma_eid_t)) != GEN_OK) {
        GEN_LOG_ERROR("Decode eid failed, as base64 decode failed, jetty id(" << jettyId << ")");
        return GEN_INVALID_PARAM;
    }

    return GEN_OK;
}
} // namespace

Result UrmaLinkInfo::BuildUrmaJson(const UrmaLinkInfo &info, JsonNode &root)
{
    std::string eidText;
    if (Base64::Encode(info.JettyId().eid.raw, sizeof(urma_eid_t), eidText) != GEN_OK ||
        eidText.size() != Base64::EncodedLength(sizeof(urma_eid_t))) {
        GEN_LOG_ERROR("Export urma info failed, as encode eid failed, jetty id(" << info.JettyId().id << ")");
        return GEN_ERROR;
    }

    bool ok = root.PutChildString(GEN_INFO_KIND, info.Kind()) &&
              root.PutChildInt64(GEN_INFO_VERSION, static_cast<int64_t>(info.Version())) &&
              root.PutChildString(GEN_INFO_LINK_TYPE, GenettyTypeStr(info.Type())) &&
              root.PutChildString(GEN_INFO_LINK_VENDOR, VendorTypeStr(info.Vendor())) &&
              root.PutChildInt64(GEN_INFO_LINK_ID, static_cast<int64_t>(info.Id())) &&
              root.PutChildInt64(GEN_INFO_LINK_DEVICE_ID, static_cast<int64_t>(info.DeviceId())) &&
              root.PutChildString(URMA_INFO_JETTY_EID, eidText) &&
              root.PutChildInt64(URMA_INFO_JETTY_UASID, static_cast<int64_t>(info.JettyId().uasid)) &&
              root.PutChildInt64(URMA_INFO_JETTY_ID, static_cast<int64_t>(info.JettyId().id)) &&
              root.PutChildInt64(URMA_INFO_JETTY_TOKEN, static_cast<int64_t>(info.Token()));
    if (!ok) {
        GEN_LOG_ERROR("Export urma info failed, as put json fields failed, jetty id(" << info.JettyId().id << ")");
        return GEN_ERROR;
    }

    return GEN_OK;
}

bool UrmaLinkInfo::ExtractUrmaFields(JsonNode &root, TmpUrmaJsonFields &fields) noexcept
{
    std::string typeText;
    std::string vendorText;
    bool ok = root.GetChildString(GEN_INFO_KIND, fields.kind) && root.GetChildInt64(GEN_INFO_VERSION, fields.version) &&
              root.GetChildString(GEN_INFO_LINK_TYPE, typeText) &&
              root.GetChildString(GEN_INFO_LINK_VENDOR, vendorText) &&
              root.GetChildInt64(GEN_INFO_LINK_ID, fields.id) &&
              root.GetChildInt64(GEN_INFO_LINK_DEVICE_ID, fields.deviceId) &&
              root.GetChildString(URMA_INFO_JETTY_EID, fields.eid) &&
              root.GetChildInt64(URMA_INFO_JETTY_UASID, fields.uasid) &&
              root.GetChildInt64(URMA_INFO_JETTY_ID, fields.jettyId) &&
              root.GetChildInt64(URMA_INFO_JETTY_TOKEN, fields.token);
    if (!ok) {
        return false;
    }

    if (!GenettyTypeFromStr(typeText, fields.type) || !VendorTypeFromStr(vendorText, fields.vendor)) {
        GEN_LOG_ERROR("Import urma info failed, as type(" << typeText << ") or vendor(" << vendorText
                                                          << ") is invalid");
        return false;
    }

    return true;
}

bool UrmaLinkInfo::ValidateUrmaFields(const TmpUrmaJsonFields &fields) noexcept
{
    if (fields.kind != GEN_INFO_LINK_KIND_VALUE) {
        GEN_LOG_ERROR("Import urma info failed, as kind(" << fields.kind << ") is invalid, expect("
                                                          << GEN_INFO_LINK_KIND_VALUE << ")");
        return false;
    }
    if (fields.version < 0 || fields.version > UINT16_MAX) {
        GEN_LOG_ERROR("Import urma info failed, as version(" << fields.version << ") is out of range");
        return false;
    }
    if (fields.id < 0 || fields.id > UINT32_MAX) {
        GEN_LOG_ERROR("Import urma info failed, as id(" << fields.id << ") is out of range");
        return false;
    }
    if (fields.deviceId < 0 || fields.deviceId > UINT16_MAX) {
        GEN_LOG_ERROR("Import urma info failed, as device id(" << fields.deviceId << ") is out of range");
        return false;
    }
    if (fields.uasid < 0 || fields.uasid > UINT32_MAX) {
        GEN_LOG_ERROR("Import urma info failed, as uasid(" << fields.uasid << ") is out of range");
        return false;
    }
    if (fields.jettyId < 0 || fields.jettyId > UINT32_MAX) {
        GEN_LOG_ERROR("Import urma info failed, as jetty id(" << fields.jettyId << ") is out of range");
        return false;
    }
    if (fields.token < 0 || fields.token > UINT32_MAX) {
        GEN_LOG_ERROR("Import urma info failed, as token(" << fields.token << ") is out of range");
        return false;
    }

    return true;
}

Result UrmaLinkInfo::Export(genetty_link_info_t *info, uint32_t flags) noexcept
{
    /* step1: check the parameters */
    GEN_ASSERT_MSG_RETURN(info != nullptr, "Invalid param, info is null", GEN_INVALID_PARAM);
    (void)flags; /* the flags is reserved for now */

    /* step2: build the json object of the urma link info */
    JsonNode root;
    auto result = BuildUrmaJson(*this, root);
    if (result != GEN_OK) {
        return result;
    }

    /* step3: serialize the json object to text */
    std::ostringstream stream;
    auto error = root.Serialize(stream);
    if (!error.empty()) {
        GEN_LOG_ERROR("Export urma info failed, as serialize json failed(" << error << "), jetty id(" << JettyId().id
                                                                           << ")");
        return GEN_ERROR;
    }

    /* step4: copy the text into the output, the buffer is allocated here */
    const std::string text = stream.str();
    auto buffer = static_cast<char *>(malloc(text.size() + 1));
    if (buffer == nullptr) {
        GEN_LOG_ERROR("Export urma info failed, as malloc " << text.size() << " bytes failed, jetty id(" << JettyId().id
                                                            << ")");
        return GEN_MALLOC_FAILED;
    }

    (void)memcpy(buffer, text.data(), text.size());
    buffer[text.size()] = '\0';
    info->data = buffer;
    info->length = static_cast<uint32_t>(text.size());

    GEN_LOG_DEBUG("Export urma info finished, jetty id(" << JettyId().id << "), uasid(" << JettyId().uasid
                                                         << "), token(" << token_ << ")");
    return GEN_OK;
}

Result UrmaLinkInfo::Import(genetty_link_info_t *info, uint32_t flags) noexcept
{
    /* step1: check the parameters */
    GEN_ASSERT_MSG_RETURN(info != nullptr, "Invalid param, info is null", GEN_INVALID_PARAM);
    GEN_ASSERT_MSG_RETURN(info->data != nullptr, "Invalid param, info data is null", GEN_INVALID_PARAM);
    GEN_ASSERT_MSG_RETURN(info->length != 0, "Invalid param, info length is 0", GEN_INVALID_PARAM);
    (void)flags; /* the flags is reserved for now */

    /* step2: parse the json text */
    JsonNode root;
    auto error = JsonNode::Deserialize(root, std::string(info->data, info->length));
    if (!error.empty()) {
        GEN_LOG_ERROR("Import urma info failed, as parse json failed(" << error << "), length(" << info->length << ")");
        return GEN_INVALID_PARAM;
    }

    /* step3: extract and validate the fields */
    TmpUrmaJsonFields fields{};
    if (!ExtractUrmaFields(root, fields) || !ValidateUrmaFields(fields)) {
        return GEN_INVALID_PARAM;
    }

    /* step4: decode the eid from base64 text */
    urma_jetty_id_t peerJettyId{};
    if (DecodeEid(fields.eid, static_cast<uint32_t>(fields.jettyId), peerJettyId.eid.raw) != GEN_OK) {
        GEN_LOG_ERROR("Import urma info failed, as decode eid failed, jetty id(" << fields.jettyId << ")");
        return GEN_INVALID_PARAM;
    }
    peerJettyId.uasid = static_cast<uint32_t>(fields.uasid);
    peerJettyId.id = static_cast<uint32_t>(fields.jettyId);

    /* step5: assign the member variables only when all of them are valid */
    Version(static_cast<uint16_t>(fields.version));
    Type(fields.type);
    Vendor(fields.vendor);
    Id(static_cast<uint32_t>(fields.id));
    DeviceId(static_cast<uint16_t>(fields.deviceId));
    JettyId(peerJettyId);
    Token(static_cast<uint32_t>(fields.token));

    GEN_LOG_DEBUG("Import urma info finished, jetty id(" << peerJettyId.id << "), uasid(" << peerJettyId.uasid
                                                         << "), token(" << token_ << ")");
    return GEN_OK;
}
} // namespace urma
} // namespace openDCC
} // namespace ock
