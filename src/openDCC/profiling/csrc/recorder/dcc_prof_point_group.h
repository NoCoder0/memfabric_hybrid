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

#ifndef MF_DCC_PROF_POINT_GROUP_H
#define MF_DCC_PROF_POINT_GROUP_H

#include <cstdint>
#include <vector>

#include "dcc_prof_logger.h"
#include "dcc_prof_point.h"

namespace ock {
namespace openDCC {
namespace profiling {

/* Per-thread trace point counters, one group is created lazily by each recording thread. */
class ProfilePointGroup final {
public:
    explicit ProfilePointGroup(uint32_t pointCount);

    int Record(uint32_t id, const char *name, uint64_t timestamp, bool good) noexcept;

    const std::vector<ProfilePoint> &Points() const noexcept;

private:
    std::vector<ProfilePoint> points_;
};

__attribute__((always_inline)) inline ProfilePointGroup::ProfilePointGroup(uint32_t pointCount)
    : points_(pointCount)
{
    for (uint32_t i = 0; i < pointCount; ++i) {
        points_[i].id = i;
    }
}

__attribute__((always_inline)) inline int ProfilePointGroup::Record(uint32_t id, const char *name, uint64_t timestamp,
                                                                    bool good) noexcept
{
    if (UNLIKELY(id >= points_.size())) {
        DCC_LOG_ERROR("profile point id " << id << " is out of range " << points_.size());
        return -1;
    }

    auto &point = points_[id];
    if (UNLIKELY(point.hasName == 0)) {
        point.SetName(name);
    }

    point.Record(timestamp, good);
    return 0;
}

__attribute__((always_inline)) inline const std::vector<ProfilePoint> &ProfilePointGroup::Points() const noexcept
{
    return points_;
}

} // namespace profiling
} // namespace openDCC
} // namespace ock

#endif //MF_DCC_PROF_POINT_GROUP_H
