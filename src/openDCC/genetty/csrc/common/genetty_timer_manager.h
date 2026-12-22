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
#ifndef MF_OPENDCC_GENETTY_TIMER_MANAGER_H
#define MF_OPENDCC_GENETTY_TIMER_MANAGER_H

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <system_error>

#include "genetty_common_includes.h"

namespace ock {
namespace openDCC {
constexpr uint16_t TIMER_THREAD_COUNT_ = 1;

/**
 * one timer entry, it is executed when the absolute timestamp is reached
 */
class TimerEntry : public mf::Referable {
public:
    explicit TimerEntry(uint64_t absTimestamp) : absTimestamp_{absTimestamp}
    {
        id_ = NEXT_TIMER_ID.fetch_add(1, std::memory_order_relaxed);
    }

    ~TimerEntry() override = default;

    /* called when the timer expires */
    virtual void Execute() noexcept = 0;

    /* convert milliseconds to microseconds */
    static constexpr uint64_t Ms2Us(uint64_t ms) noexcept
    {
        return ms * 1000ULL;
    }

    /* get the timer id */
    uint64_t Id() const noexcept;
    /* get the absolute timestamp in microseconds */
    uint64_t AbsTimestamp() const noexcept;
    /* check whether the timer is still enabled */
    bool Enabled() const noexcept;

    /* disable the timer atomically, return true only when this call disables it */
    bool DisableWithCAS() noexcept;

protected:
    uint64_t id_ = 0;                /* timer entry id */
    uint64_t absTimestamp_ = 0;      /* absolute timestamp */
    std::atomic<bool> enabled{true}; /* enable or disable */

private:
    static std::atomic<uint64_t> NEXT_TIMER_ID;
};
using TimerEntryPtr = Ref<TimerEntry>;

/**
 * one timer thread, polls the timer queue and executes the expired timers
 */
class TimerThread : public Referable {
public:
    explicit TimerThread(uint16_t index) noexcept : index_(index) {}
    ~TimerThread() noexcept override;

    /* start the timer thread */
    Result Start() noexcept;
    /* stop the timer thread */
    void Stop() noexcept;

    /* append one timer to the queue */
    bool Enqueue(TimerEntryPtr &timer) noexcept;

private:
    /* use linux poll for timer */
    void RunInThread() noexcept;

private:
    std::thread thread_;                /* thread */
    std::mutex mutex_;                  /* mutex */
    bool inited_{false};                /* inited flag */
    std::atomic<bool> stopping_{false}; /* stop flag */
    uint32_t capacity_ = 10240;         /* queue capacity */
    const uint16_t index_;              /* index of the timer thread */
    std::deque<TimerEntryPtr> timers_;  /*  timers in pending status */
};
using TimerThreadPtr = Ref<TimerThread>;

/**
 * manages all timer threads
 */
class TimerManager {
public:
    static TimerManager &Instance() noexcept
    {
        static TimerManager instance;
        return instance;
    }

public:
    /* start all timer threads */
    Result Start() noexcept;
    /* stop all timer threads */
    void Stop() noexcept;
    /* enqueue one timer to the timer threads */
    bool Enqueue(TimerEntryPtr &timer) noexcept;

private:
    /* create and start all timer threads */
    Result StartTimerThreads() noexcept;
    /* stop all timer threads */
    void StopTimerThreads() noexcept;

private:
    std::mutex mutex_;                            /* mutex */
    bool started_{false};                         /* started flag */
    TimerThreadPtr threads_[TIMER_THREAD_COUNT_]; /* timer handler thread */
    std::atomic<uint16_t> nextThread_{0};         /* round robin index of the timer threads */
};

ALWAYS_INLINE bool TimerEntry::DisableWithCAS() noexcept
{
    bool expected = true;
    return enabled.compare_exchange_strong(expected, false, std::memory_order_acq_rel);
}

ALWAYS_INLINE uint64_t TimerEntry::Id() const noexcept
{
    return id_;
}

ALWAYS_INLINE uint64_t TimerEntry::AbsTimestamp() const noexcept
{
    return absTimestamp_;
}

ALWAYS_INLINE bool TimerEntry::Enabled() const noexcept
{
    return enabled.load(std::memory_order_acquire);
}

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_GENETTY_TIMER_MANAGER_H
