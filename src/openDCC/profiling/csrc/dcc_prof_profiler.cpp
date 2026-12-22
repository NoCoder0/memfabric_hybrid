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

#include "dcc_prof_profiler.h"

#include <sstream>

#include "dcc_prof_logger.h"
#include "dcc_profile_tid.h"
#include "recorder/dcc_prof_combiner.h"

namespace ock {
namespace openDCC {
namespace profiling {

thread_local ProfilePointGroup *Profiler::tlsGroup_ = nullptr;

Profiler &Profiler::Instance() noexcept
{
    static Profiler profiler;
    return profiler;
}

int32_t Profiler::Init(dcc_prof_options_t *options) noexcept
{
    if (options == nullptr) {
        DCC_LOG_ERROR("profile init failed, options is null");
        return -1;
    }

    std::lock_guard<std::mutex> guard(mutex_);
    if (inited_ || options->enabled == 0) {
        return 0;
    }
    if (options->enable_p99 != 0) {
        DCC_LOG_WARN("profile p99 collection is not supported, it is ignored");
    }

    groups_.reserve(1024);
    if (options->enable_rest_viewer != 0) {
        viewer_ = std::make_unique<RestViewer>();
        if (viewer_->Start(DCC_PROF_REST_VIEWER_PORT, [this] { return BuildText(); }) != 0) {
            DCC_LOG_WARN("profile REST viewer start failed, port " << DCC_PROF_REST_VIEWER_PORT);
            viewer_.reset();
        }
    }

    inited_ = true;
    dcc_prof_enabled = 1;
    DCC_LOG_INFO("profile init success, REST viewer " << options->enable_rest_viewer);
    return 0;
}

void Profiler::UnInit() noexcept
{
    dcc_prof_enabled = 0;

    /* The viewer thread calls BuildText(), so it must be stopped without holding the mutex. */
    std::unique_ptr<RestViewer> viewer;
    {
        std::lock_guard<std::mutex> guard(mutex_);
        viewer = std::move(viewer_);
        inited_ = false;
    }
    if (viewer != nullptr) {
        viewer->Stop();
    }
}

std::string Profiler::BuildText() noexcept
{
    std::vector<const ProfilePointGroup *> groups;
    {
        std::lock_guard<std::mutex> guard(mutex_);
        groups.reserve(groups_.size());
        for (const auto &group : groups_) {
            groups.push_back(group);
        }
    }

    std::vector<ProfilePoint> points;
    if (ProfileCombiner::Combine(groups, static_cast<uint32_t>(DCC_PROF_TID_MAX), points) != 0) {
        return "profile data is not available\n";
    }

    std::ostringstream oss;
    ProfileCombiner::OutputText(oss, points);
    return oss.str();
}

} // namespace profiling
} // namespace openDCC
} // namespace ock
