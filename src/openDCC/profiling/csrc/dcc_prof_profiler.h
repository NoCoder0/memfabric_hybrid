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

/**
 * @file dcc_prof_profiler.h
 * @brief Profiler singleton of the openDCC profiling module.
 */

#ifndef MF_DCC_PROF_PROFILER_H
#define MF_DCC_PROF_PROFILER_H

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "dcc_profile.h"
#include "dcc_prof_logger.h"
#include "dcc_profile_tid.h"
#include "recorder/dcc_prof_point_group.h"
#include "viewer/dcc_rest_viewer.h"

namespace ock {
namespace openDCC {
namespace profiling {

/* Records trace points into thread local groups and combines them for the REST viewer. */
class Profiler final {
public:
    static Profiler &Instance() noexcept;
    ~Profiler() = default;

    Profiler(const Profiler &) = delete;
    Profiler &operator=(const Profiler &) = delete;

    int32_t Init(dcc_prof_options_t *options) noexcept;
    void UnInit() noexcept;
    int Record(uint32_t pointId, const char *name, uint64_t timestamp, bool good) noexcept;

private:
    Profiler() = default;

    ProfilePointGroup *GetThreadGroup() noexcept;

    std::string BuildText() noexcept;

private:
    std::mutex mutex_;
    bool inited_ = false;
    /* Groups live for the process lifetime so that the thread local pointers stay valid. */
    std::vector<ProfilePointGroup *> groups_;
    std::unique_ptr<RestViewer> viewer_;

    static thread_local ProfilePointGroup *tlsGroup_;
};

__attribute__((always_inline)) inline int Profiler::Record(uint32_t pointId, const char *name, uint64_t timestamp,
                                                           bool good) noexcept
{
    auto *group = tlsGroup_;
    if (LIKELY(group != nullptr)) {
        return group->Record(pointId, name, timestamp, good);
    }

    group = GetThreadGroup();
    if (group == nullptr) {
        return -1;
    }
    return group->Record(pointId, name, timestamp, good);
}

__attribute__((always_inline)) inline ProfilePointGroup *Profiler::GetThreadGroup() noexcept
{
    std::lock_guard<std::mutex> guard(mutex_);
    if (!inited_) {
        DCC_LOG_ERROR("profile record failed, profiler is not initialized");
        return nullptr;
    }

    auto *group = new ProfilePointGroup(static_cast<uint32_t>(DCC_PROF_TID_MAX));
    groups_.push_back(group);
    tlsGroup_ = group;
    return tlsGroup_;
}

} // namespace profiling
} // namespace openDCC
} // namespace ock

#endif //MF_DCC_PROF_PROFILER_H
