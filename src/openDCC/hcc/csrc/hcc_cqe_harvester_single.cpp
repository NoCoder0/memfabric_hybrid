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
 * @file hcc_cqe_harvester.cpp
 * @brief Implementation of the internal CQE harvester.
 */

#include "hcc_cqe_harvester_single.h"

#include <cstdio>
#include <cerrno>
#include <exception>
#include <poll.h>
#include <pthread.h>

#include "genetty.h"

namespace ock {
namespace openDCC {
namespace {
constexpr int32_t CQ_POLL_BATCH_SIZE = 64;
constexpr int32_t CQ_EVENT_POLL_TIMEOUT_MS = 100;
} // namespace

void HccCqeSingleHarvester::DestroyCqs(std::vector<genetty_cq_t> &cqs) noexcept
{
    /* step1: destroy each created cq */
    for (auto cq : cqs) {
        if (cq != nullptr) {
            genetty_cq_destroy(cq, 0);
        }
    }

    /* step2: clear the cq list */
    cqs.clear();
}

Result HccCqeSingleHarvester::CreateCqs(const HccCqOptions &options, genetty_context_t context,
                                  std::vector<genetty_cq_t> &cqs) noexcept
{
    /* step1: clear the cq list */
    cqs.clear();

    /* step2: create cqs one by one with the given context */
    for (uint16_t i = 0; i < options.cqCountPerDevice; ++i) {
        genetty_cq_options_t cqOptions{};
        genetty_cq_options_init(&cqOptions);
        cqOptions.context = context;
        cqOptions.queue_depth = options.cqDepth;
        if (!options.ipMask.empty()) {
            (void)snprintf(cqOptions.preferred_ip_mask, sizeof(cqOptions.preferred_ip_mask), "%s",
                           options.ipMask.c_str());
        }

        genetty_cq_t cq = genetty_cq_create(&cqOptions);
        if (UNLIKELY(cq == nullptr)) {
            HCC_LOG_ERROR("Create cqe harvester cq failed, index("
                          << i << "), cq count(" << options.cqCountPerDevice << "), cq depth(" << options.cqDepth
                          << "), ip mask(" << options.ipMask << "), device index(" << options.deviceIndex << ")");
            HccCqeSingleHarvester::DestroyCqs(cqs);
            return HCC_ERROR;
        }
        cqs.push_back(cq);
    }

    return HCC_OK;
}

Result HccCqeSingleHarvester::PrepareCqs(const HccCqOptions &options, genetty_type_t type,
                                   std::vector<genetty_cq_t> &cqs) noexcept
{
    /* step1: check the genetty type */
    if (UNLIKELY(type == GEN_TYPE_INVALID)) {
        HCC_LOG_ERROR("Prepare cqe harvester cqs failed as genetty type is invalid");
        return HCC_NOT_INITIALIZED;
    }

    /* step2: get the genetty context by the options */
    genetty_context_t context = nullptr;
    if (!options.ipMask.empty()) {
        std::string ipMask = options.ipMask;
        context = genetty_context_get_by_ip(type, ipMask.data(), 0);
    } else if (options.deviceIndex == UINT16_MAX) {
        context = genetty_context_get_by_policy(type, GEN_CTX_POLICY_NUMA_AFFINITY, 0);
    } else {
        context = genetty_context_get_by_id(type, options.deviceIndex, 0);
    }
    if (UNLIKELY(context == nullptr)) {
        HCC_LOG_ERROR("Prepare cqe harvester cqs failed as get context failed, type("
                      << type << "), ip mask(" << options.ipMask << "), device index(" << options.deviceIndex << ")");
        return HCC_DEVICE_ERROR;
    }

    /* step3: create cqs and return the context */
    Result result = CreateCqs(options, context, cqs);
    genetty_context_return(context, 0);
    return result;
}

Result HccCqeSingleHarvester::Start(const HccCqOptions &options, genetty_type_t type) noexcept
{
    /* step1: verify options */
    Result result = VerifyOptions(options);
    if (UNLIKELY(result != HCC_OK)) {
        return result;
    }

    /* step2: check started with lock */
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_) {
        HCC_LOG_INFO("Start cqe harvester skipped as already started");
        return HCC_OK;
    }

    /* step3: create the completion queues with the contexts */
    result = PrepareCqs(options, type, cqs_);
    if (UNLIKELY(result != HCC_OK)) {
        return result;
    }

    /* step4: start the polling thread */
    options_ = options;
    stopping_ = false;
    try {
        thread_ = std::thread(&HccCqeSingleHarvester::RunInThread, this);
    } catch (const std::exception &e) {
        HCC_LOG_ERROR("Start cqe harvester failed as start thread failed, error(" << e.what() << ")");
        DestroyCqs(cqs_);
        return HCC_START_FAILED;
    }

    started_ = true;
    HCC_LOG_DEBUG("Start cqe harvester successfully, cq count(" << cqs_.size() << "), event poll("
                                                                << options_.cqEventPoll << ")");
    return HCC_OK;
}

void HccCqeSingleHarvester::Stop() noexcept
{
    /* step1: check started with lock */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!started_) {
        HCC_LOG_DEBUG("Stop cqe harvester skipped as not started");
        return;
    }

    /* step2: stop the polling thread and release cqs */
    StopInner();

    /* step3: reset the started flag */
    started_ = false;
}

genetty_cq_t HccCqeSingleHarvester::GetCq() const noexcept
{
    if (cqs_.empty()) {
        return nullptr;
    }

    return cqs_.front();
}

Result HccCqeSingleHarvester::VerifyOptions(const HccCqOptions &options) noexcept
{
    /* step1: check the cq depth */
    if (UNLIKELY(options.cqDepth == 0)) {
        HCC_LOG_ERROR("Verify cqe harvester options failed as cq depth is 0");
        return HCC_INVALID_PARAM;
    }

    /* step2: check the cq count per device */
    if (UNLIKELY(options.cqCountPerDevice == 0)) {
        HCC_LOG_ERROR("Verify cqe harvester options failed as cq count per device is 0, cq depth("
                      << options.cqDepth << "), mode(" << options.mode << ")");
        return HCC_INVALID_PARAM;
    }

    return HCC_OK;
}

void HccCqeSingleHarvester::StopInner() noexcept
{
    /* step1: mark stopping and join the polling thread */
    stopping_ = true;
    if (thread_.joinable()) {
        thread_.join();
    }

    /* step2: destroy cqs and reset the stopping flag */
    DestroyCqs(cqs_);
    stopping_ = false;
    HCC_LOG_DEBUG("Stop cqe harvester successfully");
}

void HccCqeSingleHarvester::RunInThread() noexcept
{
    /* step1: set the thread name and log start */
    (void)pthread_setname_np(pthread_self(), "hcc_cqe_harvest");
    HCC_LOG_DEBUG("Cqe harvester thread started, cq count(" << cqs_.size() << "), event poll(" << options_.cqEventPoll
                                                            << ")");

    /* step2: run the polling loop by the configured poll mode */
    if (options_.cqEventPoll) {
        EventPoll();
    } else {
        BusyPoll();
    }

    /* step3: log thread exit */
    HCC_LOG_INFO("HCC Cqe harvester thread exited");
}

void HccCqeSingleHarvester::EventPoll() noexcept
{
    /* step1: get the event fd of each cq */
    std::vector<struct pollfd> pollFds(cqs_.size());
    for (size_t i = 0; i < cqs_.size(); ++i) {
        int32_t result = genetty_cq_get_event_fd(cqs_[i], &pollFds[i].fd, 0);
        if (UNLIKELY(result != HCC_OK || pollFds[i].fd < 0)) {
            HCC_LOG_ERROR("Get cq event fd failed, cq(" << cqs_[i] << "), fd(" << pollFds[i].fd << "), result("
                                                        << result << ")");
            pollFds[i].fd = -1;
            pollFds[i].events = 0;
            continue;
        }
        pollFds[i].events = POLLIN;
    }

    genetty_cq_wc_t wcs[CQ_POLL_BATCH_SIZE]{};
    while (!stopping_) {
        /* step2: wait for cq events and harvest completions */
        int32_t ret = poll(pollFds.data(), pollFds.size(), CQ_EVENT_POLL_TIMEOUT_MS);
        if (ret < 0) {
            if (errno != EINTR) {
                HCC_LOG_ERROR("Poll cq event fds failed, cq count(" << cqs_.size() << "), errno(" << errno << ")");
            }
            continue;
        }

        /* step3: poll completions of the ready cqs and dispatch the callback */
        for (size_t i = 0; i < pollFds.size(); ++i) {
            if ((pollFds[i].revents & POLLIN) == 0) {
                continue;
            }

            int32_t polled = genetty_cq_poll(cqs_[i], CQ_POLL_BATCH_SIZE, wcs, 0);
            if (UNLIKELY(polled < 0)) {
                HCC_LOG_ERROR("Event poll cq failed, cq(" << cqs_[i] << "), result(" << polled << ")");
                break;
            }

            if (polled > 0 && options_.cqCallback != nullptr) {
                int32_t callbackResult = options_.cqCallback(wcs, static_cast<uint32_t>(polled));
                if (UNLIKELY(callbackResult != HCC_OK)) {
                    HCC_LOG_INFO("Cq callback failed, cq(" << cqs_[i] << "), wc count(" << polled << "), result("
                                                           << callbackResult << ")");
                }
            }

            /* step4: ack and rearm the cq event */
            int32_t ackResult = genetty_cq_ack(cqs_[i], 1, 0);
            int32_t rearmResult = genetty_cq_rearm(cqs_[i], 0, 0);
            if (UNLIKELY(ackResult != HCC_OK || rearmResult != HCC_OK)) {
                HCC_LOG_INFO("Ack or rearm cq event failed, cq(" << cqs_[i] << "), ack result(" << ackResult
                                                                 << "), rearm result(" << rearmResult << ")");
            }
        }
    }
}

void HccCqeSingleHarvester::BusyPoll() noexcept
{
    /* step1: poll all cqs until stopped */
    genetty_cq_wc_t wcs[CQ_POLL_BATCH_SIZE]{};
    while (!stopping_) {
        for (auto cq : cqs_) {
            int32_t polled = genetty_cq_poll(cq, CQ_POLL_BATCH_SIZE, wcs, 0);
            if (UNLIKELY(polled < 0)) {
                HCC_LOG_ERROR("Busy poll cq failed, cq(" << cq << "), result(" << polled << ")");
                break;
            }
            if (polled == 0 || options_.cqCallback == nullptr) {
                continue;
            }

            /* step2: dispatch the polled completions to the callback */
            int32_t callbackResult = options_.cqCallback(wcs, static_cast<uint32_t>(polled));
            if (UNLIKELY(callbackResult != HCC_OK)) {
                HCC_LOG_INFO("Cq callback failed, cq(" << cq << "), wc count(" << polled << "), result("
                                                       << callbackResult << ")");
            }
        }
    }
}

} // namespace openDCC
} // namespace ock
