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
 * @file genetty_timer_manager.cpp
 * @brief Implementation of the timer manager shared by openDCC modules.
 */

#include "genetty_timer_manager.h"

#include <algorithm>
#include <poll.h>
#include <pthread.h>

#include "mf_monotonic_time.h"

namespace ock {
namespace openDCC {
namespace {
/* poll timeout is in milliseconds, 1ms is the smallest interval it can express */
constexpr int TIMER_POLL_INTERVAL_MS = 1;
} // namespace

std::atomic<uint64_t> TimerEntry::NEXT_TIMER_ID{0};

TimerThread::~TimerThread() noexcept
{
    Stop();
}

Result TimerThread::Start() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (inited_) {
        GEN_LOG_INFO("Timer thread already started");
        return GEN_OK;
    }

    stopping_ = false;
    try {
        thread_ = std::thread(&TimerThread::RunInThread, this);
    } catch (const std::system_error &e) {
        GEN_LOG_ERROR("Start timer thread failed, create thread failed, error(" << e.what() << ")");
        return GEN_ERROR;
    }

    inited_ = true;
    GEN_LOG_DEBUG("Timer thread started, capacity(" << capacity_ << ")");
    return GEN_OK;
}

void TimerThread::Stop() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        return;
    }
    stopping_ = true;

    if (thread_.joinable()) {
        thread_.join();
    }

    inited_ = false;
    stopping_ = false;
    timers_.clear();
    GEN_LOG_DEBUG("Timer thread stopped");
}

bool TimerThread::Enqueue(TimerEntryPtr &timer) noexcept
{
    if (UNLIKELY(timer == nullptr)) {
        GEN_LOG_ERROR("Enqueue timer failed as timer is null");
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (UNLIKELY(!inited_)) {
        GEN_LOG_ERROR("Enqueue timer failed as timer thread is not started, timer id(" << timer->Id() << ")");
        return false;
    }

    if (UNLIKELY(timers_.size() >= capacity_)) {
        GEN_LOG_ERROR("Enqueue timer failed as timer queue is full, size(" << timers_.size() << "), capacity("
                                                                           << capacity_ << ")");
        return false;
    }

    timers_.push_back(timer);
    GEN_LOG_DEBUG("Enqueue timer successfully, timer id(" << timer->Id() << "), abs timestamp(" << timer->AbsTimestamp()
                                                          << ")");
    return true;
}

void TimerThread::RunInThread() noexcept
{
    std::string threadName = "dcc_timer" + std::to_string(index_);
    (void)pthread_setname_np(pthread_self(), threadName.c_str());

    while (!stopping_) {
        TimerEntryPtr timer;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!timers_.empty()) {
                timer = timers_.front();
                timers_.pop_front();
            }
        }

        if (timer == nullptr) {
            (void)::poll(nullptr, 0, TIMER_POLL_INTERVAL_MS);
            continue;
        }

        if (!timer->Enabled()) {
            continue;
        }

        uint64_t now = mf::MonotonicTime::TimeUs();
        while (!stopping_ && now < timer->AbsTimestamp()) {
            (void)::poll(nullptr, 0, TIMER_POLL_INTERVAL_MS);
            now = mf::MonotonicTime::TimeUs();
        }

        if (stopping_) {
            break;
        }

        timer->Execute();
    }

    GEN_LOG_INFO("Timer thread exiting");
}

Result TimerManager::Start() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_) {
        GEN_LOG_DEBUG("Timer manager already started");
        return GEN_OK;
    }

    Result result = StartTimerThreads();
    if (result != GEN_OK) {
        GEN_LOG_ERROR("Start timer manager failed as start timer threads failed, result(" << result << ")");
        return result;
    }

    started_ = true;
    GEN_LOG_DEBUG("Timer manager started");
    return GEN_OK;
}

void TimerManager::Stop() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!started_) {
        GEN_LOG_DEBUG("Timer manager is not started");
        return;
    }

    StopTimerThreads();
    started_ = false;
    GEN_LOG_DEBUG("Timer manager stopped");
}

bool TimerManager::Enqueue(TimerEntryPtr &timer) noexcept
{
    if (UNLIKELY(timer == nullptr)) {
        GEN_LOG_INFO("Enqueue timer to manager failed as timer is null");
        return false;
    }

    uint16_t index = nextThread_.fetch_add(1, std::memory_order_relaxed) % TIMER_THREAD_COUNT_;
    auto &timerThread = threads_[index];
    if (UNLIKELY(timerThread == nullptr)) {
        GEN_LOG_ERROR("Enqueue timer to manager failed as timer thread is not started, index("
                      << index << "), timer id(" << timer->Id() << ")");
        return false;
    }

    return timerThread->Enqueue(timer);
}

Result TimerManager::StartTimerThreads() noexcept
{
    for (uint16_t i = 0; i < TIMER_THREAD_COUNT_; ++i) {
        auto timerThread = mf::MakeRef<TimerThread>(i);
        if (timerThread == nullptr) {
            GEN_LOG_ERROR("Start timer threads failed as allocate timer thread failed, index(" << i << ")");
            StopTimerThreads();
            return GEN_MALLOC_FAILED;
        }

        Result result = timerThread->Start();
        if (result != GEN_OK) {
            GEN_LOG_ERROR("Start timer threads failed as start thread failed, index(" << i << "), result(" << result
                                                                                      << ")");
            StopTimerThreads();
            return result;
        }
        threads_[i] = timerThread;
    }

    return GEN_OK;
}

void TimerManager::StopTimerThreads() noexcept
{
    for (auto &timerThread : threads_) {
        if (timerThread != nullptr) {
            timerThread->Stop();
            timerThread = nullptr;
        }
    }
}
} // namespace openDCC
} // namespace ock
