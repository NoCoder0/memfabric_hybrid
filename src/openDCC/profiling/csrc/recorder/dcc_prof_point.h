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

#ifndef MF_DCC_PROF_POINT_H
#define MF_DCC_PROF_POINT_H

#include <algorithm>
#include <cstdint>

#include "dcc_prof_short_string.h"

namespace ock {
namespace openDCC {
namespace profiling {

/* Counters of one trace point inside one thread, failures do not contribute to the latency. */
struct ProfilePoint {
    uint32_t id = 0;
    uint32_t hasName = 0;
    struct Data {
        uint64_t success_count = 0;
        uint64_t failure_count = 0;
        uint64_t total_time = 0;
        uint64_t min_time = UINT64_MAX;
        uint64_t max_time = 0;
    } data;
    ShortString name;

    void Record(uint64_t timestamp, bool good) noexcept;

    void SetName(const char *newName) noexcept;
};

__attribute__((always_inline)) inline void ProfilePoint::Record(uint64_t timestamp, bool good) noexcept
{
    if (!good) {
        ++data.failure_count;
        return;
    }

    ++data.success_count;
    data.total_time += timestamp;
    data.min_time = std::min(data.min_time, timestamp);
    data.max_time = std::max(data.max_time, timestamp);
}

__attribute__((always_inline)) inline void ProfilePoint::SetName(const char *newName) noexcept
{
    name.assign(newName);
    hasName = (newName != nullptr && newName[0] != '\0') ? 1U : 0U;
}

static_assert(sizeof(ProfilePoint) == 64, "ProfilePoint must stay 64 bytes");

} // namespace profiling
} // namespace openDCC
} // namespace ock

#endif //MF_DCC_PROF_POINT_H
