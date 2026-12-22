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
 * @file hcc_cqe_harvester.h
 * @brief Internal CQE harvester used by the HCC point-to-point path.
 */
#ifndef MF_OPENDCC_HCC_CQE_HARVESTER_H
#define MF_OPENDCC_HCC_CQE_HARVESTER_H
#include "hcc_def.h"
#include "hcc_types.h"
#include "genetty.h"

#include <mutex>
#include <thread>
#include <vector>

namespace ock {
namespace openDCC {
class HccCqeSingleHarvester {
public:
    Result Start(const HccCqOptions& options, genetty_type_t type) noexcept;
    void Stop() noexcept;
    /* get the first created cq, return nullptr if no cq was created */
    genetty_cq_t GetCq() const noexcept;

private:
    static Result PrepareCqs(const HccCqOptions &options, genetty_type_t type,
                             std::vector<genetty_cq_t> &cqs) noexcept;
    static Result CreateCqs(const HccCqOptions &options, genetty_context_t context,
                            std::vector<genetty_cq_t> &cqs) noexcept;
    static void DestroyCqs(std::vector<genetty_cq_t> &cqs) noexcept;

    Result VerifyOptions(const HccCqOptions& options) noexcept;
    void StopInner() noexcept;
    void RunInThread() noexcept;
    void EventPoll() noexcept;
    void BusyPoll() noexcept;

private:
    std::mutex mutex_;
    bool started_ = false;
    bool stopping_ = false;
    HccCqOptions options_;
    std::thread thread_;
    std::vector<genetty_cq_t> cqs_;
};
} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_CQE_HARVESTER_H
