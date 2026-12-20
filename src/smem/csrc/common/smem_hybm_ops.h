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

#ifndef MF_SMEM_HYBM_OPS_H
#define MF_SMEM_HYBM_OPS_H

#include <vector>
#include "hybm_big_mem.h"
#include "hybm_ptracer.h"

namespace ock {
namespace smem {

inline int32_t ImportSlicesWithTrace(hybm_entity_t entity, const std::vector<hybm_exchange_info> &slices,
                                     void **addresses, uint32_t flags) noexcept
{
    TP_TRACE_BEGIN(TP_SMEM_GROUP_IMPORT_SLICES);
    const auto ret = hybm_import(entity, slices.data(), slices.size(), addresses, flags);
    TP_TRACE_END(TP_SMEM_GROUP_IMPORT_SLICES, ret == BM_OK ? 0 : 1);
    return ret;
}

inline int32_t MmapWithTrace(hybm_entity_t entity) noexcept
{
    TP_TRACE_BEGIN(TP_SMEM_GROUP_MMAP);
    const auto ret = hybm_mmap(entity, 0);
    TP_TRACE_END(TP_SMEM_GROUP_MMAP, ret == BM_OK ? 0 : 1);
    return ret;
}

} // namespace smem
} // namespace ock

#endif // MF_SMEM_HYBM_OPS_H
