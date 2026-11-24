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
#ifndef MF_GENETTY_DEVICE_AICPU_H
#define MF_GENETTY_DEVICE_AICPU_H

#include "genetty_verbs_info.h"
#include "under_api/hccp/genetty_dl_hccp_api.h"

namespace ock::openDCC::verbs {
inline constexpr uint32_t A3_RDMA_BATCH_LIMIT = 127;
// The frozen SDK modes support at least 16 outstanding READs.
inline constexpr uint32_t A3_RDMA_READ_LIMIT = 16;

Result AcquireSharedDeviceRdev(uint32_t phyId, std::string &ip, void *&rdev, void *&lease) noexcept;
Result ReleaseSharedDeviceRdev(void *&rdev, void *&lease) noexcept;

class DeviceAicpuTransfer {
public:
    Result Create(void *rdev, HccpQpExtAttrs &attrs, void *&qp, uint32_t userId, uint32_t logicId) noexcept;
    Result ExportDrain(VerbsDrainInfo &drain) noexcept;
    Result Submit(const genetty_batch_op_data_t *data, uint32_t count, genetty_op_type_t op,
                  const VerbsDrainInfo &drain, uint32_t readWindow) noexcept;
    int32_t Poll() noexcept;
    Result Quiesce() noexcept;
    Result Release() noexcept;
    bool Active() const noexcept { return deviceQp_ != 0; }

private:
    Result Prepare() noexcept;
    Result PrepareNotify() noexcept;

    void *rdev_ = nullptr;
    void *binary_ = nullptr;
    void *function_ = nullptr;
    void *stream_ = nullptr;
    void *doorbellStream_ = nullptr;
    void *notify_ = nullptr;
    void *completion_ = nullptr;
    void *descriptor_ = nullptr;
    void *output_ = nullptr;
    void *drainBuffer_ = nullptr;
    void *drainMr_ = nullptr;
    uint64_t deviceQp_ = 0;
    uint64_t doorbellAddress_ = 0;
    uint64_t notifyAddress_ = 0;
    uint64_t wrId_ = 1;
    uint32_t dbIndex_ = 0;
    uint32_t userId_ = 0;
    uint32_t logicId_ = 0;
    uint32_t sqId_ = 0;
    uint32_t streamId_ = 0;
    uint32_t notifyLkey_ = 0;
    uint32_t drainRkey_ = 0;
    uint32_t pendingWqes_ = 0;
    bool submitted_ = false;
    bool notifyEnqueued_ = false;
};
} // namespace ock::openDCC::verbs

#endif // MF_GENETTY_DEVICE_AICPU_H
