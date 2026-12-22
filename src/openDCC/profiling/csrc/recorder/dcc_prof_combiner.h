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

#ifndef MF_DCC_PROF_COMBINER_H
#define MF_DCC_PROF_COMBINER_H

#include <cstdint>
#include <iosfwd>
#include <vector>

#include "dcc_prof_point.h"
#include "dcc_prof_point_group.h"

namespace ock {
namespace openDCC {
namespace profiling {

/* Combines the counters of all thread groups and formats the result as text. */
class ProfileCombiner final {
public:
    /* Sum all groups into one point array, the result keeps pointCount entries. */
    static int Combine(const std::vector<const ProfilePointGroup *> &groups, uint32_t pointCount,
                       std::vector<ProfilePoint> &out) noexcept;

    /* Format the combined points as a text table. */
    static void OutputText(std::ostream &os, const std::vector<ProfilePoint> &points) noexcept;
};

} // namespace profiling
} // namespace openDCC
} // namespace ock

#endif //MF_DCC_PROF_COMBINER_H
