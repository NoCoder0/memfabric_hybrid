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
#ifndef MF_GENETTY_VENDOR_TYPE_H
#define MF_GENETTY_VENDOR_TYPE_H

#include "common/genetty_common_includes.h"

namespace ock {
namespace openDCC {
enum VendorType : uint64_t {
    VT_INVALID = 0,
    VT_ASCEND_UB = 1 << 1,
    VT_ASCEND_NOC = 1 << 2,
    VT_ASCEND_182X = 1 << 3,
    VT_KUNPENG_UB = 1 << 4,
    VT_MLX_HOST_CX = 1 << 5,
    VT_HW_HOST_182X = 1 << 6,
};

inline VendorType GetVendorType(const std::string &name)
{
    if (name == "ascend_ub") {
        return VendorType::VT_ASCEND_UB;
    }

    if (name == "ascend_noc") {
        return VendorType::VT_ASCEND_NOC;
    }

    if (name == "ascend_182x") {
        return VendorType::VT_ASCEND_182X;
    }

    if (name == "kunpeng_ub") {
        return VendorType::VT_KUNPENG_UB;
    }

    if (name == "mlx_host_cx") {
        return VendorType::VT_MLX_HOST_CX;
    }

    if (name == "hw_host_182x") {
        return VendorType::VT_HW_HOST_182X;
    }

    return VendorType::VT_INVALID;
}

inline const std::string GetVendorType(const VendorType &type)
{
    switch (type) {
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
            break;
    }

    return "Invalid";
}
} // namespace openDCC
} // namespace ock

#endif // MF_GENETTY_VENDOR_TYPE_H
