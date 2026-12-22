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
#include "genetty_types.h"

namespace ock {
namespace openDCC {
std::string ProtocolStr(PROTOCOL protocol) noexcept
{
    std::string str;
    if ((protocol & GEN_PROT_HOST_RDMA) == GEN_PROT_HOST_RDMA) {
        str += "host_rdma|";
    }

    if ((protocol & GEN_PROT_HOST_URMA) == GEN_PROT_HOST_URMA) {
        str += "host_urma|";
    }

    if ((protocol & GEN_PROT_DEVICE_RDMA) == GEN_PROT_DEVICE_RDMA) {
        str += "device_rdma|";
    }

    if ((protocol & GEN_PROT_DEVICE_URMA) == GEN_PROT_DEVICE_URMA) {
        str += "device_urma|";
    }

    if ((protocol & GEN_PROT_DEVICE_INITIATED_RDMA) == GEN_PROT_DEVICE_INITIATED_RDMA) {
        str += "device_initiated_rdma|";
    }

    if ((protocol & GEN_PROT_DEVICE_INITIATED_URMA) == GEN_PROT_DEVICE_INITIATED_URMA) {
        str += "device_initiated_urma|";
    }

    if (str.empty()) {
        return protocol == 0 ? "none" : "unknown";
    }

    str.pop_back(); /* remove the last separator */
    return str;
}

std::string CtxPolicyStr(CONTEXT_POLICY policy) noexcept
{
    std::string str;
    if ((policy & GEN_CTX_POLICY_NUMA_AFFINITY) == GEN_CTX_POLICY_NUMA_AFFINITY) {
        str += "numa_affinity|";
    }

    if ((policy & GEN_CTX_POLICY_DEVICE_BALANCED) == GEN_CTX_POLICY_DEVICE_BALANCED) {
        str += "device_balanced|";
    }

    if (str.empty()) {
        return policy == 0 ? "none" : "unknown";
    }

    str.pop_back(); /* remove the last separator */
    return str;
}

const char *MemTypeStr(genetty_mem_type_t type) noexcept
{
    switch (type) {
        case MT_HOST_DRAM:
            return "host_dram";
        case MT_DEVICE_HBM:
            return "device_hbm";
        case MT_INVALID:
            return "invalid";
        default:
            return "unknown";
    }
}

bool MemTypeFromStr(const std::string &text, genetty_mem_type_t &type) noexcept
{
    if (text == "host_dram") {
        type = MT_HOST_DRAM;
    } else if (text == "device_hbm") {
        type = MT_DEVICE_HBM;
    } else if (text == "invalid" || text == "unknown") {
        type = MT_INVALID;
    } else {
        return false;
    }

    return true;
}

const char *GenettyTypeStr(genetty_type_t type) noexcept
{
    switch (type) {
        case HOST_RDMA_GENETTY:
            return "host_rdma";
        case HOST_URMA_GENETTY:
            return "host_urma";
        case DEVICE_RDMA_GENETTY:
            return "device_rdma";
        case DEVICE_URMA_GENETTY:
            return "device_urma";
        case DEVICE_INITIATED_RDMA_GENETTY:
            return "device_initiated_rdma";
        case DEVICE_INITIATED_URMA_GENETTY:
            return "device_initiated_urma";
        case GEN_TYPE_INVALID:
            return "invalid";
        default:
            return "unknown";
    }
}

bool GenettyTypeFromStr(const std::string &text, genetty_type_t &type) noexcept
{
    if (text == "host_rdma") {
        type = HOST_RDMA_GENETTY;
    } else if (text == "host_urma") {
        type = HOST_URMA_GENETTY;
    } else if (text == "device_rdma") {
        type = DEVICE_RDMA_GENETTY;
    } else if (text == "device_urma") {
        type = DEVICE_URMA_GENETTY;
    } else if (text == "device_initiated_rdma") {
        type = DEVICE_INITIATED_RDMA_GENETTY;
    } else if (text == "device_initiated_urma") {
        type = DEVICE_INITIATED_URMA_GENETTY;
    } else if (text == "invalid" || text == "unknown") {
        type = GEN_TYPE_INVALID;
    } else {
        return false;
    }

    return true;
}

const char *VendorTypeStr(VendorType vendor) noexcept
{
    switch (vendor) {
        case VT_ASCEND_UB:
            return "ascend_ub";
        case VT_ASCEND_NOC:
            return "ascend_noc";
        case VT_ASCEND_182X:
            return "ascend_182x";
        case VT_KUNPENG_UB:
            return "kunpeng_ub";
        case VT_MLX_HOST_CX:
            return "mlx_host_cx";
        case VT_HW_HOST_182X:
            return "hw_host_182x";
        default:
            return "invalid";
    }
}

bool VendorTypeFromStr(const std::string &text, VendorType &vendor) noexcept
{
    if (text == "ascend_ub") {
        vendor = VT_ASCEND_UB;
    } else if (text == "ascend_noc") {
        vendor = VT_ASCEND_NOC;
    } else if (text == "ascend_182x") {
        vendor = VT_ASCEND_182X;
    } else if (text == "kunpeng_ub") {
        vendor = VT_KUNPENG_UB;
    } else if (text == "mlx_host_cx") {
        vendor = VT_MLX_HOST_CX;
    } else if (text == "hw_host_182x") {
        vendor = VT_HW_HOST_182X;
    } else if (text == "invalid") {
        vendor = VT_INVALID;
    } else {
        return false;
    }

    return true;
}

std::ostream &operator<<(std::ostream &os, GenettyCQPollingType pollingType) noexcept
{
    switch (pollingType) {
        case GCQ_TYPE_EVENT:
            return os << "event";
        case GCQ_TYPE_BUSY:
            return os << "busy";
        default:
            break;
    }

    return os << "unknown";
}

std::ostream &operator<<(std::ostream &os, genetty_type_t type) noexcept
{
    switch (type) {
        case HOST_RDMA_GENETTY:
            return os << "host_rdma";
        case HOST_URMA_GENETTY:
            return os << "host_urma";
        case DEVICE_RDMA_GENETTY:
            return os << "device_rdma";
        case DEVICE_URMA_GENETTY:
            return os << "device_urma";
        case DEVICE_INITIATED_RDMA_GENETTY:
            return os << "device_initiated_rdma";
        case DEVICE_INITIATED_URMA_GENETTY:
            return os << "device_initiated_urma";
        default:
            break;
    }

    return os << "unknown";
}

std::ostream &operator<<(std::ostream &os, genetty_mem_type_t memType) noexcept
{
    switch (memType) {
        case MT_HOST_DRAM:
            return os << "host_dram";
        case MT_DEVICE_HBM:
            return os << "device_hbm";
        default:
            break;
    }

    return os << "unknown";
}

std::ostream &operator<<(std::ostream &os, GennettyCtxGetPolicy policy) noexcept
{
    switch (policy) {
        case GCCP_INVALID:
            return os << "invalid";
        case GCCP_BY_DEVICE_ID:
            return os << "by_device_id";
        case GCCP_BY_IP:
            return os << "by_ip";
        case GCCP_AUTO:
            return os << "auto";
        default:
            break;
    }

    return os << "unknown";
}

std::ostream &operator<<(std::ostream &os, const GenettyCtxGetOptions &options) noexcept
{
    os << "genetty ctx get options [policy: " << options.type << ", device id: " << options.deviceId
       << ", ip mask: " << options.ipMask << ", flags: " << options.flags
       << ", which auto policy: " << CtxPolicyStr(options.whichAutoPolicy) << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const GenettyCQOptions &options) noexcept
{
    os << "genetty cq options [event fd: ";
    if (options.eventFd == UINT32_MAX) {
        os << "internal";
    } else {
        os << options.eventFd;
    }

    os << ", queue depth: " << options.queueDepth << ", flags: " << options.flags
       << ", vendor: " << GetVendorType(options.vendor) << ", polling type: " << options.polling_type
       << ", device id: " << options.deviceId << ", preferred ip mask: " << options.preferred_ip_mask
       << ", lock free: " << static_cast<uint32_t>(options.lockFree) << ", context: " << options.context << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const GenettyOptions &options) noexcept
{
    os << "genetty options [cq: " << (options.cq.Get() != nullptr) << ", sq depth: " << options.sqDepth
       << ", rq depth: " << options.rqDepth << ", flags: " << options.flags
       << ", vendor: " << GetVendorType(options.vendor) << ", lock free: " << static_cast<uint32_t>(options.lockFree)
       << ", service level: " << options.serviceLevel << ", traffic class: " << options.trafficClass
       << ", timeout factor: " << options.timeoutFactor << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const GenettyBackendOptions &options) noexcept
{
    os << "genetty backend options [protocol: " << ProtocolStr(options.protocol)
       << ", vendor: " << GetVendorType(options.vendor) << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const genetty_cq_options_t &options) noexcept
{
    os << "genetty cq options [event fd: " << options.event_fd << ", queue depth: " << options.queue_depth
       << ", flags: " << options.flags << ", preferred ip mask: " << options.preferred_ip_mask
       << ", lock free: " << static_cast<uint32_t>(options.lock_free) << ", context: " << options.context << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const genetty_options_t &options) noexcept
{
    os << "genetty options [cq: " << options.cq_handle << ", sq depth: " << options.sq_depth
       << ", rq depth: " << options.rq_depth << ", flags: " << options.flags
       << ", lock free: " << static_cast<uint32_t>(options.lock_free) << ", service level: " << options.service_level
       << ", traffic class: " << options.traffic_class << ", timeout factor: " << options.timeout_factor << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const genetty_batch_op_options_t &options) noexcept
{
    os << "genetty batch op options [usr ctx: 0x" << std::hex << options.usr_ctx << std::dec << ", imm: " << options.imm
       << ", op type: " << static_cast<int32_t>(options.op_type)
       << ", signal: " << static_cast<uint32_t>(options.signal)
       << ", kick db: " << static_cast<uint32_t>(options.kick_db) << ", flags: " << options.flags << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const genetty_batch_op_data_t &data) noexcept
{
    os << "genetty batch op data [local: " << data.laddress << ", local size: " << data.lsize << ", lkey: " << data.lkey
       << ", remote: " << data.raddress << ", remote size: " << data.rsize << ", rkey: " << data.rkey << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const genetty_memory_segment_t &segment) noexcept
{
    os << "genetty memory info [type: " << segment.type << ", address: 0x" << std::hex << segment.address << std::dec
       << ", size: " << segment.size << ", lkey: " << segment.lkey << ", rkey: " << segment.rkey
       << ", device id: " << segment.device_id << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const genetty_link_info_t &info) noexcept
{
    os << "genetty link info [length: " << info.length << ", data: ";
    if (info.data != nullptr && info.length != 0) {
        os.write(info.data, static_cast<std::streamsize>(info.length));
    }
    os << "]";
    return os;
}

} // namespace openDCC
} // namespace ock
