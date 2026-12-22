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

#include "dcc_prof_combiner.h"

#include <algorithm>
#include <iomanip>
#include <ostream>
#include <string>

#include "dcc_prof_logger.h"

namespace ock {
namespace openDCC {
namespace profiling {

namespace {
constexpr int NAME_COLUMN_WIDTH = 30;
constexpr int COLUMN_WIDTH = 20;
} // namespace

int ProfileCombiner::Combine(const std::vector<const ProfilePointGroup *> &groups, uint32_t pointCount,
                             std::vector<ProfilePoint> &out) noexcept
{
    out.assign(pointCount, ProfilePoint{});
    for (uint32_t i = 0; i < pointCount; ++i) {
        out[i].id = i;
    }

    for (const auto *group : groups) {
        if (group == nullptr) {
            continue;
        }
        if (group->Points().size() != pointCount) {
            DCC_LOG_ERROR("profile combine failed, group point count " << group->Points().size() << " should be "
                                                                       << pointCount);
            return -1;
        }

        for (uint32_t i = 0; i < pointCount; ++i) {
            const auto &src = group->Points()[i];
            auto &dst = out[i];
            if (dst.hasName == 0 && src.hasName != 0) {
                dst.name = src.name;
                dst.hasName = src.hasName;
            }
            dst.data.success_count += src.data.success_count;
            dst.data.failure_count += src.data.failure_count;
            dst.data.total_time += src.data.total_time;
            dst.data.min_time = std::min(dst.data.min_time, src.data.min_time);
            dst.data.max_time = std::max(dst.data.max_time, src.data.max_time);
        }
    }
    return 0;
}

void ProfileCombiner::OutputText(std::ostream &os, const std::vector<ProfilePoint> &points) noexcept
{
    os << std::left << std::setw(NAME_COLUMN_WIDTH) << "[NAME]" << std::setw(COLUMN_WIDTH) << "SUCCESS"
       << std::setw(COLUMN_WIDTH) << "FAILURE" << std::setw(COLUMN_WIDTH) << "TOTAL" << std::setw(COLUMN_WIDTH)
       << "AVG" << std::setw(COLUMN_WIDTH) << "MAX" << std::setw(COLUMN_WIDTH) << "MIN" << "\n";

    for (const auto &point : points) {
        if (point.hasName == 0) {
            continue;
        }
        const auto average = point.data.success_count == 0 ? 0 : point.data.total_time / point.data.success_count;
        const auto minimum = point.data.success_count == 0 ? 0 : point.data.min_time;
        os << std::left << std::setw(NAME_COLUMN_WIDTH) << ("[" + std::string(point.name.c_str()) + "]")
           << std::setw(COLUMN_WIDTH) << point.data.success_count << std::setw(COLUMN_WIDTH)
           << point.data.failure_count << std::setw(COLUMN_WIDTH) << point.data.total_time
           << std::setw(COLUMN_WIDTH) << average << std::setw(COLUMN_WIDTH) << point.data.max_time
           << std::setw(COLUMN_WIDTH) << minimum << "\n";
    }
}

} // namespace profiling
} // namespace openDCC
} // namespace ock
