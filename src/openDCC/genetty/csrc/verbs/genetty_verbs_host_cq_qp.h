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
#ifndef MF_OPENDCC_GENETTY_VERBS_HOST_H
#define MF_OPENDCC_GENETTY_VERBS_HOST_H

#include "genetty_verbs_host_wrapper.h"

namespace ock {
namespace openDCC {
namespace verbs {
/**
 * @brief Genetty completion queue backed by a verbs CQ
 *
 * Creates and owns one VerbsCQ on the verbs context selected by the CQ options. It exposes the completion channel
 * fd for event-driven polling, translates ibv_wc entries to genetty work completions, and supports rearm/ack.
 * Device access information is not supported for a host RDMA CQ.
 */
class VerbsHostCQ final : public GenettyCQ {
public:
    explicit VerbsHostCQ(genetty_type_t t, const VerbsContextPtr &ctx) noexcept : GenettyCQ(t), ctx_(ctx) {}
    ~VerbsHostCQ() noexcept override
    {
        /* since this is a final class, we can call virtual function in deconstructor */
        Destroy();
    }

    Result Initialize(const GenettyCQOptions &options) noexcept override;
    void Destroy() noexcept override;

    int32_t GetEventFd(int32_t *fd, uint32_t flags) noexcept override;
    int32_t Poll(int32_t num, genetty_cq_wc_t *wc, uint32_t flags) noexcept override;
    int32_t Rearm(int32_t solicited_only, uint32_t flags) noexcept override;
    int32_t Ack(int32_t eventCount, uint32_t flags) noexcept override;
    Result GetDeviceAccessInfo(uint32_t flags, genetty_cq_device_access_info_t *info) noexcept override;

    const VerbsCQPtr &Cq() const noexcept
    {
        return cq_;
    }

private:
    static genetty_op_status_t ConvertVerbsWcStatus(ibv_wc_status status) noexcept;
    static genetty_op_type_t ConvertVerbsWcOpcode(ibv_wc_opcode opcode) noexcept;

    Result VerifyOptions(const GenettyCQOptions &options) noexcept;
    void DestroyInner() noexcept;

private:
    const VerbsContextPtr ctx_;
    VerbsCQPtr cq_;
    GenettyCQOptions options_;
    std::mutex mutex_;
    bool inited_ = false;

    friend class VerbsHostQp;
};

ALWAYS_INLINE genetty_op_status_t VerbsHostCQ::ConvertVerbsWcStatus(ibv_wc_status status) noexcept
{
    switch (status) {
        case IBV_WC_SUCCESS:
            return OPS_SUCCESS;
        case IBV_WC_RETRY_EXC_ERR:
        case IBV_WC_RNR_RETRY_EXC_ERR:
        case IBV_WC_RESP_TIMEOUT_ERR:
            return OPS_TIMEOUT;
        case IBV_WC_LOC_ACCESS_ERR:
            return OPS_LOCAL_ACCESS_ERROR;
        case IBV_WC_REM_ACCESS_ERR:
            return OPS_REMOTE_ACCESS_ERROR;
        default:
            return OPS_LINK_BROKEN;
    }
}

ALWAYS_INLINE genetty_op_type_t VerbsHostCQ::ConvertVerbsWcOpcode(ibv_wc_opcode opcode) noexcept
{
    switch (opcode) {
        case IBV_WC_RDMA_READ:
            return OP_READ;
        case IBV_WC_RDMA_WRITE:
            return OP_WRITE;
        case IBV_WC_RECV_RDMA_WITH_IMM:
            return OP_WRITE_IMM;
        default:
            return OP_UNKNOWN;
    }
}

ALWAYS_INLINE int32_t VerbsHostCQ::Rearm(int32_t solicited_only, uint32_t flags) noexcept
{
    auto result = cq_->Rearm(solicited_only != 0);
    if (UNLIKELY(result != GEN_OK)) {
        GEN_LOG_ERROR("Rearm cq failed, " << cq_ << ", result(" << result << "), solicited only(" << solicited_only
                                          << "), flags(" << flags << ")");
        return result;
    }

    return GEN_OK;
}

ALWAYS_INLINE int32_t VerbsHostCQ::Ack(int32_t eventCount, uint32_t flags) noexcept
{
    /* caller must ensure the param is valid */
    cq_->Ack(static_cast<uint32_t>(eventCount));
    return GEN_OK;
}

/**
 * @brief Genetty endpoint backed by a verbs RC QP
 *
 * Creates one VerbsQP on the context of the supplied VerbsHostCQ, exports/imports the QP connection information to
 * move the QP through INIT/RTR/RTS, and posts batches of RDMA read/write/write-with-imm operations. A batch builds
 * multiple linked WQEs and kicks the doorbell only once.
 */
class VerbsHostQp final : public Genetty {
public:
    explicit VerbsHostQp(genetty_type_t t) noexcept : Genetty(t) {}
    ~VerbsHostQp() noexcept override
    {
        /* since this is a final class, we can call virtual function in deconstructor */
        Destroy();
    }

    Result Initialize(const GenettyOptions &options) noexcept override;
    void Destroy() noexcept override;

    Result Export(uint32_t flags, genetty_link_info_t *info) override;
    Result Import(uint32_t flags, genetty_link_info_t *info) override;

    Result BatchPost(genetty_batch_op_data_t *op_data, uint32_t batchSize,
                     genetty_batch_op_options_t *options) noexcept override;
    Result GetDeviceAccessInfo(uint32_t flags, genetty_device_access_info_t *info) noexcept override;

private:
    Result VerifyOptions(const GenettyOptions &options) noexcept;
    Result BuildWr(genetty_batch_op_data_t &opData, genetty_batch_op_options_t &options, struct ibv_send_wr &wr,
                   struct ibv_sge &sge) noexcept;
    void DestroyInner() noexcept;

private:
    VerbsQPPtr qp_;          /* real qp */
    GenettyOptions options_; /* options of the genetty */
    std::mutex mutex_;       /* mutex */
    bool inited_ = false;    /* init flag */
};
} // namespace verbs
} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_GENETTY_VERBS_HOST_H
