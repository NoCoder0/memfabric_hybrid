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
#include "genetty_verbs_host_cq_qp.h"

#include <arpa/inet.h>
#include <cstring>
#include <memory>
#include <new>

#include "genetty_verbs_info.h"

namespace ock {
namespace openDCC {
namespace verbs {
/**
 * Functions of the host cq
 */
Result VerbsHostCQ::VerifyOptions(const GenettyCQOptions &options) noexcept
{
    if (UNLIKELY(options.queueDepth == 0)) {
        GEN_LOG_ERROR("Verify cq options failed, as queue depth is 0");
        return GEN_INVALID_PARAM;
    }

    if (UNLIKELY(options.polling_type >= GCQ_TYPE_COUNT)) {
        GEN_LOG_ERROR("Verify cq options failed, as polling type("
                      << options.polling_type << ") is invalid, queue depth(" << options.queueDepth << ")");
        return GEN_INVALID_PARAM;
    }

    return GEN_OK;
}

Result VerbsHostCQ::Initialize(const GenettyCQOptions &options) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (inited_) {
        GEN_LOG_DEBUG("Already initialized, cq(" << id_ << ")");
        return GEN_OK;
    }

    /* step1: verify options */
    auto result = VerifyOptions(options);
    if (result != GEN_OK) {
        GEN_LOG_ERROR("Initialize cq failed, as verify options failed, result(" << result << "), queue depth("
                                                                                << options.queueDepth << ")");
        return result;
    }

    /* step2: verify context create the verbs cq */
    if (UNLIKELY(ctx_ == nullptr)) {
        GEN_LOG_ERROR("Initialize cq failed, ctx is null");
        return GEN_ERROR;
    }

    result = ctx_->CreateCq(options.queueDepth, options.polling_type, cq_);
    if (result != GEN_OK) {
        GEN_LOG_ERROR("Initialize cq failed, as create verbs cq failed, result("
                      << result << "), queue depth(" << options.queueDepth << "), polling type(" << options.polling_type
                      << ")");
        return result;
    }

    /* step3: assign id */
    options_ = options;
    id_ = GENETTY_CQ_ID_GENERATOR.fetch_add(1, std::memory_order_relaxed);
    inited_ = true;

    GEN_LOG_DEBUG("Initialize cq(" << id_ << ") finished, queue depth(" << options.queueDepth << "), polling type("
                                   << options.polling_type << ")");
    return GEN_OK;
}

void VerbsHostCQ::Destroy() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        GEN_LOG_DEBUG("Not initialized, cq(" << id_ << ")");
        return;
    }

    DestroyInner();

    inited_ = false;
}

void VerbsHostCQ::DestroyInner() noexcept
{
    if (cq_ != nullptr) {
        cq_->Destroy();
        cq_ = nullptr;
    }

    GEN_LOG_DEBUG("Destroy cq(" << id_ << ") finished, queue depth(" << options_.queueDepth << ")");
}

int32_t VerbsHostCQ::GetEventFd(int32_t *fd, uint32_t flags) noexcept
{
    if (UNLIKELY(fd == nullptr)) {
        GEN_LOG_ERROR("Get cq event fd failed, as fd is null, " << cq_);
        return GEN_INVALID_PARAM;
    }

    if (UNLIKELY(cq_ == nullptr)) {
        GEN_LOG_ERROR("Get cq event fd failed, as cq is not initialized, " << cq_);
        return GEN_NOT_INITIALIZED;
    }

    auto eventFd = cq_->Fd();
    if (UNLIKELY(eventFd < 0)) {
        GEN_LOG_ERROR("Get cq event fd failed, as the cq has no event channel, " << cq_ << ", flags(" << flags << ")");
        return GEN_ERROR;
    }

    *fd = eventFd;
    GEN_LOG_DEBUG("Get cq event fd(" << eventFd << ") successfully, cq(" << id_ << ")");
    return GEN_OK;
}

int32_t VerbsHostCQ::Poll(int32_t num, genetty_cq_wc_t *wc, uint32_t flags) noexcept
{
    /* caller must ensure the param is valid */
    std::unique_ptr<struct ibv_wc[]> rawWcs(new (std::nothrow) struct ibv_wc[num]());
    if (UNLIKELY(rawWcs == nullptr)) {
        GEN_LOG_ERROR("Poll cq failed, as allocate wc array failed, " << cq_ << ", num(" << num << ")");
        return GEN_MALLOC_FAILED;
    }

    auto polled = cq_->Poll(num, rawWcs.get());
    if (UNLIKELY(polled < 0)) {
        GEN_LOG_ERROR("Poll cq failed, " << cq_ << ", num(" << num << "), flags(" << flags << ")");
        return GEN_ERROR;
    }

    for (int32_t i = 0; i < polled; i++) {
        const auto &rawWc = rawWcs[i];
        wc[i].status = ConvertVerbsWcStatus(rawWc.status);
        wc[i].genetty_id = rawWc.qp_num;
        wc[i].usr_ctx = rawWc.wr_id;
        wc[i].imm = static_cast<uint64_t>(rawWc.imm_data);
        wc[i].type = ConvertVerbsWcOpcode(rawWc.opcode);
        if (UNLIKELY(wc[i].type == OP_UNKNOWN)) {
            GEN_LOG_ERROR("Poll cq got unsupported opcode, opcode("
                          << static_cast<int32_t>(rawWc.opcode) << "), status(" << static_cast<int32_t>(rawWc.status)
                          << "), cq(" << cq_ << "), qp num(" << rawWc.qp_num << ")");
        }
    }

    return polled;
}

Result VerbsHostCQ::GetDeviceAccessInfo(uint32_t flags, genetty_cq_device_access_info_t *info) noexcept
{
    if (UNLIKELY(info == nullptr)) {
        GEN_LOG_ERROR("Get cq device access info failed, as info is null, " << cq_);
        return GEN_INVALID_PARAM;
    }

    /* the host rdma cq has no address which can be accessed by the device */
    GEN_LOG_ERROR("Get cq device access info failed, as it is not supported by the host rdma cq, " << cq_
                                                                                                  << ", flags(" << flags
                                                                                                  << ")");
    return GEN_ERROR;
}

/**
 * Functions of the host genetty qp
 */
Result VerbsHostQp::VerifyOptions(const GenettyOptions &options) noexcept
{
    if (UNLIKELY(options.cq == nullptr)) {
        GEN_LOG_ERROR("Verify genetty options failed, as cq is null");
        return GEN_INVALID_PARAM;
    }

    if (UNLIKELY(options.sqDepth == 0 || options.rqDepth == 0)) {
        GEN_LOG_ERROR("Verify genetty options failed, as sq depth(" << options.sqDepth << ") or rq depth("
                                                                    << options.rqDepth << ") is 0");
        return GEN_INVALID_PARAM;
    }

    return GEN_OK;
}

Result VerbsHostQp::Initialize(const GenettyOptions &options) noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (inited_) {
        GEN_LOG_DEBUG("Already initialized, genetty(" << id_ << ")");
        return GEN_OK;
    }

    /* step1: verify options */
    auto result = VerifyOptions(options);
    if (result != GEN_OK) {
        GEN_LOG_ERROR("Initialize genetty failed, as verify options failed, result("
                      << result << "), sq depth(" << options.sqDepth << "), rq depth(" << options.rqDepth << ")");
        return result;
    }

    /* step2: get the verbs cq created by this backend and check the device it works on */
    auto hostCq = mf::RefDynamicCast<VerbsHostCQ>(options.cq);
    if (UNLIKELY(hostCq == nullptr)) {
        GEN_LOG_ERROR("Initialize genetty failed, as the cq is not a verbs host cq, type(" << options.cq->Type()
                                                                                           << ")");
        return GEN_INVALID_PARAM;
    }

    if (UNLIKELY(hostCq->Type() != Type())) {
        GEN_LOG_ERROR("Initialize genetty failed, as cq type(" << hostCq->Type() << ") is not the same as qp type("
                                                               << Type() << ")");
        return GEN_INVALID_PARAM;
    }

    const auto &verbsCq = hostCq->Cq();
    if (UNLIKELY(verbsCq == nullptr || verbsCq->Context() == nullptr)) {
        GEN_LOG_ERROR("Initialize genetty failed, as the cq is not initialized, " << verbsCq << ", sq depth("
                                                                                  << options.sqDepth << ")");
        return GEN_DEVICE_ERROR;
    }

    /* step3: create the qp */
    result = verbsCq->Context()->CreateQp(options.sqDepth, options.rqDepth, verbsCq, verbsCq, qp_);
    if (result != GEN_OK) {
        GEN_LOG_ERROR("Initialize genetty failed, as create verbs qp failed, result("
                      << result << "), sq depth(" << options.sqDepth << "), rq depth(" << options.rqDepth << ")");
        return result;
    }

    /* step4: assign id */
    options_ = options;
    id_ = qp_->QpNumber();
    inited_ = true;

    GEN_LOG_WARN("Initialize genetty(" << id_ << ") finished, qp num(" << qp_->QpNumber() << "), sq depth("
                                        << options.sqDepth << ")");
    return GEN_OK;
}

void VerbsHostQp::Destroy() noexcept
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        GEN_LOG_DEBUG("Not initialized, genetty(" << id_ << ")");
        return;
    }

    DestroyInner();

    inited_ = false;
}

void VerbsHostQp::DestroyInner() noexcept
{
    uint32_t qpNum = 0;
    if (qp_ != nullptr) {
        qpNum = qp_->QpNumber();
        qp_->Destroy();
        qp_ = nullptr;
    }

    GEN_LOG_DEBUG("Destroy genetty(" << id_ << ") finished, qp num(" << qpNum << ")");
}

Result VerbsHostQp::GetDeviceAccessInfo(uint32_t flags, genetty_device_access_info_t *info) noexcept
{
    if (UNLIKELY(info == nullptr)) {
        GEN_LOG_ERROR("Get genetty device access info failed, as info is null, genetty(" << id_ << ")");
        return GEN_INVALID_PARAM;
    }

    /* the host rdma qp has no queue or door bell which can be accessed by the device */
    GEN_LOG_ERROR("Get genetty device access info failed, as it is not supported by the host rdma qp, genetty("
                  << id_ << "), flags(" << flags << ")");
    return GEN_ERROR;
}

Result VerbsHostQp::Export(uint32_t flags, genetty_link_info_t *info)
{
    /* step1: check params */
    GEN_ASSERT_MSG_RETURN(info != nullptr, "Export failed, as info is null", GEN_INVALID_PARAM);

    /* step2: lock and check if initialized */
    std::lock_guard<std::mutex> lock(mutex_);
    if (UNLIKELY(!inited_ || qp_ == nullptr)) {
        GEN_LOG_ERROR("Export failed, as genetty(" << id_ << ") is not initialized");
        return GEN_NOT_INITIALIZED;
    }

    /* step3: create VerbsLinkInfo and fill its info after get info with VerbsQP::GetLocalInfo */
    VerbsQpInfo qpInfo;
    auto result = qp_->GetLocalInfo(qpInfo);
    if (UNLIKELY(result != GEN_OK)) {
        GEN_LOG_ERROR("Export failed, as get local qp info failed, result(" << result << "), genetty(" << id_ << "), "
                                                                            << qp_);
        return result;
    }

    VerbsLinkInfo linkInfo;
    linkInfo.Type(type_);
    linkInfo.Vendor(options_.vendor);
    linkInfo.Id(id_);
    linkInfo.Qpn(qpInfo.qpNumber);
    linkInfo.Lid(qpInfo.lid);
    linkInfo.PortNum(qpInfo.portNum);
    linkInfo.Gid(qpInfo.gid);
    linkInfo.SqDepth(qp_->SendQueueDepth());
    linkInfo.RqDepth(qp_->RecvQueueDepth());

    /* step4: call VerbsLinkInfo to export info */
    result = linkInfo.Export(info, flags);
    if (UNLIKELY(result != GEN_OK)) {
        GEN_LOG_ERROR("Export failed, as export link info failed, result(" << result << "), genetty(" << id_ << "), "
                                                                           << qp_);
        return result;
    }

    GEN_LOG_DEBUG("Export finished, genetty(" << id_ << "), " << linkInfo);
    return GEN_OK;
}

Result VerbsHostQp::Import(uint32_t flags, genetty_link_info_t *info)
{
    /* step1: check params */
    GEN_ASSERT_MSG_RETURN(info != nullptr, "Import failed, as info is null", GEN_INVALID_PARAM);

    /* step2: lock and check if initialized */
    std::lock_guard<std::mutex> lock(mutex_);
    if (UNLIKELY(!inited_ || qp_ == nullptr)) {
        GEN_LOG_ERROR("Import failed, as genetty(" << id_ << ") is not initialized");
        return GEN_NOT_INITIALIZED;
    }

    /* step3: create VerbsLinkInfo and do import info to VerbsLinkInfo */
    VerbsLinkInfo linkInfo;
    auto result = linkInfo.Import(info, flags);
    if (UNLIKELY(result != GEN_OK)) {
        GEN_LOG_ERROR("Import failed, as import link info failed, result(" << result << "), genetty(" << id_ << ")");
        return result;
    }

    /* step4: call VerbsQP::Import to modify qp status to RTR and RTS */
    VerbsQpInfo remote;
    remote.qpNumber = linkInfo.Qpn();
    remote.lid = linkInfo.Lid();
    remote.portNum = linkInfo.PortNum();
    memcpy(remote.gid, linkInfo.Gid(), HOST_ROCE_GID_LEN);

    const auto &device = qp_->Context()->Device();
    if (UNLIKELY(device == nullptr)) {
        GEN_LOG_ERROR("Import failed, as device is null, genetty(" << id_ << "), " << qp_ << ", remote qp("
                                                                   << remote.qpNumber << ")");
        return GEN_DEVICE_ERROR;
    }

    result = qp_->Init(qp_->Context()->Device()->PortIndex());
    if (UNLIKELY(result != GEN_OK)) {
        GEN_LOG_ERROR("Import failed, as init local qp failed, result(" << result << "), genetty(" << id_ << "), "
                                                                        << qp_);
        return result;
    }

    result = qp_->Import(remote);
    if (UNLIKELY(result != GEN_OK)) {
        GEN_LOG_ERROR("Import failed, as connect qp failed, result(" << result << "), genetty(" << id_ << "), " << qp_
                                                                     << ", remote qp(" << remote.qpNumber << ")");
        return result;
    }

    GEN_LOG_DEBUG("Import finished, genetty(" << id_ << "), " << linkInfo);
    return GEN_OK;
}

Result VerbsHostQp::BuildWr(genetty_batch_op_data_t &opData, genetty_batch_op_options_t &options,
                            struct ibv_send_wr &wr, struct ibv_sge &sge) noexcept
{
    sge.addr = reinterpret_cast<uintptr_t>(opData.laddress);
    sge.length = opData.lsize;
    sge.lkey = opData.lkey;

    wr.wr_id = options.usr_ctx;
    wr.sg_list = &sge;
    wr.num_sge = 1;
    wr.next = nullptr;
    wr.send_flags = 0;

    switch (options.op_type) {
        case OP_WRITE:
            wr.opcode = IBV_WR_RDMA_WRITE;
            break;
        case OP_READ:
            wr.opcode = IBV_WR_RDMA_READ;
            break;
        case OP_WRITE_IMM:
            wr.opcode = IBV_WR_RDMA_WRITE_WITH_IMM;
            wr.imm_data = htonl(static_cast<uint32_t>(options.imm));
            break;
        default:
            GEN_LOG_ERROR("Build wr failed, as op type is not supported, genetty("
                          << id_ << "), op type(" << static_cast<int32_t>(options.op_type) << ")");
            return GEN_INVALID_PARAM;
    }

    wr.wr.rdma.remote_addr = reinterpret_cast<uintptr_t>(opData.raddress);
    wr.wr.rdma.rkey = opData.rkey;
    return GEN_OK;
}

Result VerbsHostQp::BatchPost(genetty_batch_op_data_t *op_data, uint32_t batchSize,
                              genetty_batch_op_options_t *options) noexcept
{
    /* step1: verify the parameters */
    GEN_ASSERT_MSG_RETURN(op_data != nullptr, "Invalid op data, it is null", GEN_INVALID_PARAM);
    GEN_ASSERT_MSG_RETURN(options != nullptr, "Invalid options, it is null", GEN_INVALID_PARAM);
    GEN_ASSERT_MSG_RETURN(batchSize != 0, "Invalid batch size, it is 0", GEN_INVALID_PARAM);
    GEN_ASSERT_MSG_RETURN(options->imm <= UINT32_MAX, "Invalid imm, should <=UINT32_MAX", GEN_INVALID_PARAM);

    /* step2: check the genetty */
    if (UNLIKELY(!inited_ || qp_ == nullptr)) {
        GEN_LOG_ERROR("Batch post failed, as genetty is not initialized, genetty(" << id_ << "), batch size("
                                                                                   << batchSize << ")");
        return GEN_NOT_INITIALIZED;
    }

    /* step3: check the batch size and get the thread local wqe buffers */
    if (UNLIKELY(batchSize > HOST_MAX_BATCH_WQE_COUNT)) {
        GEN_LOG_ERROR("Batch post failed, as batch size exceeds max, genetty("
                      << id_ << "), batch size(" << batchSize << "), max(" << HOST_MAX_BATCH_WQE_COUNT << ")");
        return GEN_INVALID_PARAM;
    }

    static thread_local HostVerbsBatchWqe batchWqe;
    auto *sges = batchWqe.sges;
    auto *wrs = batchWqe.wrs;
    for (uint32_t i = 0; i < batchSize; i++) {
        auto result = BuildWr(op_data[i], *options, wrs[i], sges[i]);
        if (UNLIKELY(result != GEN_OK)) {
            GEN_LOG_ERROR("Batch post failed, genetty(" << id_ << "), index(" << i << "), batch size(" << batchSize
                                                        << ")");
            return result;
        }

        if (i + 1 < batchSize) {
            wrs[i].next = &wrs[i + 1];
        }
    }

    /* step4: signal the last wqe and kick the doorbell once for the whole chain */
    if (options->signal != 0) {
        wrs[batchSize - 1].send_flags = IBV_SEND_SIGNALED;
    }

    struct ibv_send_wr *badWr = nullptr;
    auto result = qp_->PostSend(&wrs[0], &badWr);
    if (UNLIKELY(result != 0)) {
        GEN_LOG_ERROR("Batch post failed, genetty(" << id_ << "), " << qp_ << ", batch size(" << batchSize
                                                    << "), bad wr(" << badWr << "), result(" << result << ")");
        return GEN_ERROR;
    }

    GEN_LOG_DEBUG("Post finished, qp(" << qp_ << "), batch size(" << batchSize << "), op type(" << options->op_type
                                       << "), signaled(" << static_cast<uint32_t>(options->signal) << ")");
    return GEN_OK;
}
} // namespace verbs
} // namespace openDCC
} // namespace ock
