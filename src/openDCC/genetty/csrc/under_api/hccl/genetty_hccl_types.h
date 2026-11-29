/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025-2025. All rights reserved.
 * MemFabric_Hybrid is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *          http://license.coscl.org.cn/MulanPSL2
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
*/
/*
 * Related upstream references; the original source is not established.
 * https://gitcode.com/cann/hcomm/blob/v9.0.0/include/hccl/hccl_types.h
 * Upstream copyright:
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * Compared with references: Selected HCCL configuration and API definitions.
 * Upstream copyright and license notices: Open_Source_Software_Notice.md
 */
#ifndef MF_GENETTY_HCCL_TYPES_H
#define MF_GENETTY_HCCL_TYPES_H

#include <cstddef>
#include <cstdint>

namespace ock {
namespace openDCC {

constexpr uint32_t COMM_NAME_MAX_LENGTH = 128; // group name max length
constexpr uint32_t UDI_MAX_LENGTH = 128;       // UDI max length
constexpr uint32_t HCCL_COMM_CONFIG_INFO_BYTES = 24;
constexpr uint32_t HCCL_COMM_CONFIG_MAGIC_WORD = 0xf0f0f0f0;
constexpr uint32_t HCCL_COMM_CONFIG_VERSION = 10;

constexpr uint32_t HCCL_COMM_CONFIG_PAD_LEN = 4096;
struct HcclCommConfig {
    char reserved[HCCL_COMM_CONFIG_INFO_BYTES];
    uint32_t hcclBufferSize;
    uint32_t hcclDeterministic;
    char hcclCommName[COMM_NAME_MAX_LENGTH];
    char hcclUdi[UDI_MAX_LENGTH];
    uint32_t hcclOpExpansionMode; // 0:默认值  1:host  2:aicpu  3:aiv
    uint32_t hcclRdmaTrafficClass;
    uint32_t hcclRdmaServiceLevel;

    char pad[HCCL_COMM_CONFIG_PAD_LEN];
};

struct HcclCommConfigInfo {
    size_t size;
    uint32_t magicWord;
    uint32_t version;
    uint64_t reserved;
};

using HcclComm = void *;

using HcclCommInitClusterInfoMemConfig_api = int32_t (*)(const char *, uint32_t, HcclCommConfig *, HcclComm *);
} // namespace openDCC
} // namespace ock

#endif // MF_GENETTY_HCCL_TYPES_H
