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
#include "genetty_verbs_device_aicpu.h"

#include <array>

#include <arpa/inet.h>
#include <chrono>
#include <cstdlib>
#include <dlfcn.h>
#include <thread>

#include "hybm_rdma_aicpu.h"
#include "under_api/acl/genetty_dl_acl_api.h"
#include "vendor/ascend/acl_rt_def.h"
#include "vendor/ascend/dl_hal_api_def.h"
#include "vendor/ascend/dl_hccp_def.h"

namespace ock::openDCC::verbs {
namespace {
using mf::aicpu::RdmaAicpuOut;
using mf::aicpu::RdmaAicpuParam;
using mf::aicpu::RdmaSegment;

constexpr int32_t STREAM_COMPLETE = 0;
constexpr int32_t STREAM_PENDING = 1;
constexpr int32_t EVENT_NOT_RECORDED = 0;
constexpr int32_t EVENT_RECORDED = 1;
constexpr int32_t ACL_STREAM_SYNC_TIMEOUT = 507046;
constexpr uint32_t DOORBELL_STREAM_DEVICE_ONLY = 0x20;
constexpr uint32_t NOTIFY_TIMEOUT_SECONDS = 30;
constexpr uint32_t CLEANUP_TIMEOUT_MS = 32000;

class Library {
public:
    explicit Library(const char *name) noexcept : handle_(dlopen(name, RTLD_NOW | RTLD_NODELETE)) {}
    ~Library()
    {
        if (handle_ != nullptr) {
            dlclose(handle_);
        }
    }

    template <typename Type> Type Symbol(const char *name) const noexcept
    {
        return handle_ == nullptr ? nullptr : reinterpret_cast<Type>(dlsym(handle_, name));
    }

private:
    void *handle_;
};

struct RdevApi {
    using Acquire = int (*)(uint32_t, const char *, char *, uint32_t, void **, void **);
    using Release = int (*)(void **);
    Library library{"libhcomm.so"};
    Acquire acquire = library.Symbol<Acquire>("HcommDeviceRdmaAcquire");
    Release release = library.Symbol<Release>("HcommDeviceRdmaRelease");

    static const RdevApi &Get() noexcept
    {
        static const RdevApi api;
        return api;
    }
};

struct AicpuApi {
    Library ra{"libra.so"};
    Library acl{"libacl_rt.so"};
    Library runtime{"libruntime.so"};
    Library hal{"libascend_hal.so"};
    static const AicpuApi &Get() noexcept
    {
        static const AicpuApi api;
        return api;
    }

    int (*createQp)(void *, HccpQpExtAttrs *, mf::HccpAiQpInfo *, void **) =
        ra.Symbol<decltype(createQp)>("RaAiQpCreate");
    int (*notifyBase)(void *, unsigned long long *, unsigned long long *) =
        ra.Symbol<decltype(notifyBase)>("RaGetNotifyBaseAddr");
    int (*notifyMr)(void *, HccpMrInfo *) = ra.Symbol<decltype(notifyMr)>("RaGetNotifyMrInfo");
    int (*load)(const char *, mf::aclrtBinaryLoadOptions *, void **) =
        acl.Symbol<decltype(load)>("aclrtBinaryLoadFromFile");
    int (*function)(void *, const char *, void **) = acl.Symbol<decltype(function)>("aclrtBinaryGetFunction");
    int (*unload)(void *) = acl.Symbol<decltype(unload)>("aclrtBinaryUnLoad");
    int (*createStream)(void **, uint32_t, uint32_t) = acl.Symbol<decltype(createStream)>("aclrtCreateStreamWithConfig");
    int (*destroyStream)(void *) = acl.Symbol<decltype(destroyStream)>("aclrtDestroyStream");
    int (*streamId)(void *, int32_t *) = acl.Symbol<decltype(streamId)>("aclrtStreamGetId");
    int (*streamQuery)(void *, int32_t *) = acl.Symbol<decltype(streamQuery)>("aclrtStreamQuery");
    int (*streamSync)(void *, int32_t) = acl.Symbol<decltype(streamSync)>("aclrtSynchronizeStreamWithTimeout");
    int (*createEvent)(void **) = acl.Symbol<decltype(createEvent)>("aclrtCreateEvent");
    int (*destroyEvent)(void *) = acl.Symbol<decltype(destroyEvent)>("aclrtDestroyEvent");
    int (*recordEvent)(void *, void *) = acl.Symbol<decltype(recordEvent)>("aclrtRecordEvent");
    int (*eventRecorded)(void *, int32_t *) = acl.Symbol<decltype(eventRecorded)>("aclrtQueryEventStatus");
    int (*createNotify)(void **, uint64_t) = acl.Symbol<decltype(createNotify)>("aclrtCreateNotify");
    int (*destroyNotify)(void *) = acl.Symbol<decltype(destroyNotify)>("aclrtDestroyNotify");
    int (*notifyId)(void *, uint32_t *) = acl.Symbol<decltype(notifyId)>("aclrtGetNotifyId");
    int (*notifyWait)(void *, void *, uint32_t) = acl.Symbol<decltype(notifyWait)>("aclrtWaitAndResetNotify");
    int (*argsInit)(void *, void **) = acl.Symbol<decltype(argsInit)>("aclrtKernelArgsInit");
    int (*argsAppend)(void *, void *, size_t, void **) = acl.Symbol<decltype(argsAppend)>("aclrtKernelArgsAppend");
    int (*argsFinalize)(void *) = acl.Symbol<decltype(argsFinalize)>("aclrtKernelArgsFinalize");
    int (*launch)(void *, uint32_t, void *, mf::aclrtLaunchKernelCfg *, void *, void *) =
        acl.Symbol<decltype(launch)>("aclrtLaunchKernelWithConfig");
    int (*deviceInfo)(uint32_t, int32_t, int32_t, int64_t *) = runtime.Symbol<decltype(deviceInfo)>("rtGetDeviceInfo");
    int (*sqId)(void *, uint32_t *) = runtime.Symbol<decltype(sqId)>("rtStreamGetSqid");
    int (*notifyOffset)(uint32_t, halResourceIdInputInfo *, halResourceDetailInfo *) =
        hal.Symbol<decltype(notifyOffset)>("halResourceDetailQuery");
    int (*querySq)(uint32_t, halSqCqQueryInfo *) = hal.Symbol<decltype(querySq)>("halSqCqQuery");

    bool Ready() const noexcept
    {
        return createQp && notifyBase && notifyMr && load && function && unload && createStream && destroyStream &&
               streamId && streamQuery && streamSync && createEvent && destroyEvent && recordEvent &&
               eventRecorded && createNotify && destroyNotify && notifyId && notifyWait &&
               argsInit && argsAppend && argsFinalize && launch && deviceInfo && sqId && notifyOffset && querySq;
    }
};

Result SdkStatus(int status, const char *operation) noexcept
{
    if (status == 0) {
        return GEN_OK;
    }
    GEN_LOG_ERROR(operation << " failed, result(" << status << ")");
    return GEN_DEVICE_ERROR;
}
} // namespace

Result AcquireSharedDeviceRdev(uint32_t phyId, std::string &ip, void *&rdev, void *&lease) noexcept
{
    const auto &api = RdevApi::Get();
    GEN_ASSERT_MSG_RETURN(api.acquire && api.release, "The shared A3 Rdev SDK interfaces are unavailable",
                          GEN_LOAD_LIBRARY_FAILED);
    char resolved[INET_ADDRSTRLEN]{};
    auto status = api.acquire(phyId, ip.c_str(), resolved, sizeof(resolved), &rdev, &lease);
    GEN_ASSERT_MSG_RETURN(status == 0 && rdev != nullptr && lease != nullptr,
                          "Acquire shared Rdev failed, phyId(" << phyId << "), address(" << ip << "), ret(" << status
                                                               << ")",
                          GEN_DEVICE_ERROR);
    ip = resolved;
    return GEN_OK;
}

Result ReleaseSharedDeviceRdev(void *&rdev, void *&lease) noexcept
{
    auto status = RdevApi::Get().release(&lease);
    if (lease == nullptr) {
        rdev = nullptr;
    }
    return SdkStatus(status, "Release shared A3 Rdev");
}

Result DeviceAicpuTransfer::Create(void *rdev, HccpQpExtAttrs &attrs, void *&qp, uint32_t userId,
                                   uint32_t logicId) noexcept
{
    const auto &api = AicpuApi::Get();
    GEN_ASSERT_MSG_RETURN(api.Ready(), "Required A3 AICPU, HAL or RA APIs are unavailable", GEN_LOAD_LIBRARY_FAILED);
    mf::HccpAiQpInfo info{};
    auto status = api.createQp(rdev, &attrs, &info, &qp);
    GEN_ASSERT_MSG_RETURN(status == 0 && qp != nullptr && info.aiQpAddr != 0,
                          "Create AI QP failed, device(" << logicId << "), ret(" << status << ")", GEN_DEVICE_ERROR);
    rdev_ = rdev;
    userId_ = userId;
    logicId_ = logicId;
    deviceQp_ = info.aiQpAddr;
    dbIndex_ = info.dbIndex;
    return GEN_OK;
}

Result DeviceAicpuTransfer::ExportDrain(VerbsDrainInfo &drain) noexcept
{
    if (drainMr_ == nullptr) {
        if (auto ret = SdkStatus(AclApi::AclrtSetDevice(static_cast<int32_t>(userId_)), "Select A3 Drain device")) {
            return ret;
        }
        constexpr uint32_t value = 1;
        if (drainBuffer_ == nullptr) {
            if (auto ret = AclApi::AclrtMalloc(&drainBuffer_, sizeof(value), ACL_MEM_MALLOC_HUGE_FIRST)) {
                return ret;
            }
        }
        if (auto ret = AclApi::AclrtMemcpy(drainBuffer_, sizeof(value), &value, sizeof(value),
                                          ACL_MEMCPY_HOST_TO_DEVICE)) {
            return ret;
        }
        HccpMrInfo info{};
        info.addr = drainBuffer_;
        info.size = sizeof(value);
        info.access = HCCP_MR_ACCESS_REMOTE_READ;
        auto status = HccpApi::RaRegisterMr(rdev_, info, drainMr_);
        GEN_ASSERT_MSG_RETURN(status == 0 && drainMr_ != nullptr, "Register A3 Drain source failed, ret(" << status
                                                                                                        << ")",
                              GEN_DEVICE_ERROR);
        drainRkey_ = info.rkey;
    }
    drain.address = reinterpret_cast<uint64_t>(drainBuffer_);
    drain.length = sizeof(uint32_t);
    drain.rkey = drainRkey_;
    return GEN_OK;
}

Result DeviceAicpuTransfer::PrepareNotify() noexcept
{
    const auto &api = AicpuApi::Get();
    uint32_t id = 0;
    if (auto ret = SdkStatus(api.createNotify(&notify_, mf::ACL_NOTIFY_FLAG_DEVICE_ONLY), "Create A3 RDMA Notify")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.notifyId(notify_, &id), "Get A3 RDMA Notify ID")) {
        return ret;
    }
    halResourceIdInputInfo input{};
    input.type = DRV_NOTIFY_ID;
    input.resourceId = id;
    halResourceDetailInfo offset{};
    offset.type = DRV_RES_QUERY_OFFSET;
    unsigned long long base = 0;
    unsigned long long size = 0;
    HccpMrInfo mr{};
    if (auto ret = SdkStatus(api.notifyOffset(logicId_, &input, &offset), "Get A3 RDMA Notify offset")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.notifyBase(rdev_, &base, &size), "Get A3 RDMA Notify region")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.notifyMr(rdev_, &mr), "Get A3 RDMA Notify MR")) {
        return ret;
    }
    GEN_ASSERT_MSG_RETURN(base != 0 && offset.value0 <= size && size - offset.value0 >= sizeof(uint32_t),
                          "Notify register is outside the Rdev region, device(" << logicId_ << "), id(" << id << ")",
                          GEN_DEVICE_ERROR);
    notifyAddress_ = base + offset.value0;
    notifyLkey_ = mr.lkey;
    return GEN_OK;
}

Result DeviceAicpuTransfer::Prepare() noexcept
{
    const auto *root = std::getenv("ASCEND_HOME_PATH");
    GEN_ASSERT_MSG_RETURN(root != nullptr && root[0] != '\0', "Set ASCEND_HOME_PATH to load the MF AICPU kernel",
                          GEN_INVALID_PARAM);
    const auto &api = AicpuApi::Get();
    auto path = std::string(root) + "/opp/vendors/cust/op_impl/aicpu/hybm/config/libcann_hybm_kernel.json";
    mf::aclrtBinaryLoadOption option{};
    option.type = mf::aclrtBinaryLoadOptionType::ACL_RT_BINARY_LOAD_OPT_CPU_KERNEL_MODE;
    mf::aclrtBinaryLoadOptions loadOptions{&option, 1};
    if (auto ret = SdkStatus(api.load(path.c_str(), &loadOptions, &binary_), "Load MF AICPU binary")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.function(binary_, "HybmRdmaAicpuPostSend", &function_), "Find MF AICPU RDMA kernel")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.createStream(&stream_, 0, 0), "Create AICPU RDMA stream")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.createStream(&doorbellStream_, 0, DOORBELL_STREAM_DEVICE_ONLY), "Create doorbell stream")) {
        return ret;
    }
    int32_t streamId = -1;
    if (auto ret = SdkStatus(api.sqId(doorbellStream_, &sqId_), "Get A3 doorbell SQ")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.streamId(doorbellStream_, &streamId), "Get A3 doorbell stream ID")) {
        return ret;
    }
    GEN_ASSERT_MSG_RETURN(streamId >= 0 && streamId <= UINT16_MAX, "Invalid A3 doorbell stream ID(" << streamId << ")",
                          GEN_DEVICE_ERROR);
    streamId_ = static_cast<uint32_t>(streamId);

    int64_t chip = 0;
    int64_t flat = 0;
    if (auto ret = SdkStatus(api.deviceInfo(userId_, 0, 18, &chip), "Read A3 chip ID")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.deviceInfo(userId_, 0, 30, &flat), "Read A3 address mode")) {
        return ret;
    }
    auto die = (dbIndex_ & 0x00ff0000U) >> 16U;
    auto chipBase = flat != 0 ? 0x200000000000ULL : 0;
    auto chipOffset = flat != 0 ? 0x20000000000ULL : 0x80000000000ULL;
    // Use the same A3 doorbell formula as RdmaAicpuTransportManager::ComputeDoorbellAddr.
    doorbellAddress_ = 0x2000000000ULL + 0x230ULL + chipBase + chipOffset * chip + 0x10000000000ULL * die;

    if (auto ret = SdkStatus(api.createEvent(&completion_), "Create fenced RDMA completion event")) {
        return ret;
    }
    if (auto ret = PrepareNotify()) {
        return ret;
    }
    if (auto ret = AclApi::AclrtMalloc(&descriptor_, A3_RDMA_BATCH_LIMIT * sizeof(RdmaSegment), ACL_MEM_MALLOC_HUGE_FIRST)) {
        return ret;
    }
    return AclApi::AclrtMalloc(&output_, sizeof(RdmaAicpuOut), ACL_MEM_MALLOC_HUGE_FIRST);
}

Result DeviceAicpuTransfer::Submit(const genetty_batch_op_data_t *data, uint32_t count, genetty_op_type_t op,
                                   const VerbsDrainInfo &drain, uint32_t readWindow) noexcept
{
    if (auto ret = AclApi::AclrtSetDevice(static_cast<int32_t>(userId_))) {
        return SdkStatus(ret, "Select A3 RDMA device");
    }
    if (descriptor_ == nullptr) {
        if (auto ret = Prepare()) {
            return ret;
        }
    }
    std::array<RdmaSegment, A3_RDMA_BATCH_LIMIT> segments;
    for (uint32_t i = 0; i < count; ++i) {
        segments[i] = {reinterpret_cast<uint64_t>(data[i].laddress), reinterpret_cast<uint64_t>(data[i].raddress),
                       data[i].lsize, data[i].lkey, data[i].rkey};
    }
    const size_t bytes = count * sizeof(RdmaSegment);
    if (auto ret = AclApi::AclrtMemcpy(descriptor_, sizeof(segments), segments.data(), bytes,
                                      ACL_MEMCPY_HOST_TO_DEVICE)) {
        return ret;
    }
    RdmaAicpuParam arg{};
    arg.abiVersion = mf::aicpu::HYBM_RDMA_AICPU_ABI_VERSION;
    arg.qpHandle = deviceQp_;
    arg.opcode = op == OP_READ ? mf::aicpu::HYBM_RDMA_OP_READ : mf::aicpu::HYBM_RDMA_OP_WRITE;
    arg.outAddr = reinterpret_cast<uint64_t>(output_);
    arg.descAddr = reinterpret_cast<uint64_t>(descriptor_);
    arg.descCount = count;
    // The final fenced READ is the signaled completion for this SEND queue batch.
    arg.flags = mf::aicpu::HYBM_RDMA_SIGNAL_NOTIFY_ONLY_FLAG;
    if (readWindow != 0) {
        arg.flags |= mf::aicpu::HYBM_RDMA_SERIAL_READ_FLAG;
        arg.flags |= readWindow << mf::aicpu::HYBM_RDMA_READ_WINDOW_SHIFT;
    }
    arg.notifyLen = drain.length;
    arg.notifyLocalLkey = notifyLkey_;
    arg.notifyRemoteRkey = drain.rkey;
    arg.notifyLocalAddr = notifyAddress_;
    arg.notifyRemoteAddr = drain.address;
    arg.wrId = wrId_;
    pendingWqes_ = count + 1;
    wrId_ += pendingWqes_;
    arg.doorbellAddr = doorbellAddress_;
    arg.sqId = sqId_;
    arg.devId = logicId_;
    arg.sqStreamId = streamId_;

    const auto &api = AicpuApi::Get();
    void *handle = nullptr;
    void *param = nullptr;
    if (auto ret = SdkStatus(api.argsInit(function_, &handle), "Initialize AICPU args")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.argsAppend(handle, &arg, sizeof(arg), &param), "Append AICPU RDMA args")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.argsFinalize(handle), "Finalize AICPU RDMA args")) {
        return ret;
    }
    mf::aclrtLaunchKernelAttr timeout{};
    timeout.id = mf::ACL_RT_LAUNCH_KERNEL_ATTR_TIMEOUT;
    timeout.value.timeout = NOTIFY_TIMEOUT_SECONDS;
    mf::aclrtLaunchKernelCfg config{&timeout, 1};
    submitted_ = true;
    notifyEnqueued_ = false;
    if (auto ret = SdkStatus(api.launch(function_, 1, stream_, &config, handle, nullptr), "Enqueue AICPU RDMA")) {
        return ret;
    }
    if (auto ret = SdkStatus(api.notifyWait(notify_, stream_, NOTIFY_TIMEOUT_SECONDS), "Enqueue RDMA fenced Notify wait")) {
        return ret;
    }
    notifyEnqueued_ = true;
    return SdkStatus(api.recordEvent(completion_, stream_), "Record event after RDMA fenced Notify");
}

int32_t DeviceAicpuTransfer::Poll() noexcept
{
    const auto &api = AicpuApi::Get();
    int32_t status = EVENT_NOT_RECORDED;
    if (auto ret = SdkStatus(api.eventRecorded(completion_, &status), "Query fenced RDMA completion event")) {
        return ret;
    }
    if (status == EVENT_NOT_RECORDED) {
        return 0;
    }
    GEN_ASSERT_MSG_RETURN(status == EVENT_RECORDED, "Unexpected AICPU RDMA event state(" << status << ")",
                          GEN_DEVICE_ERROR);
    const auto sync = api.streamSync(stream_, 1);
    if (sync == ACL_STREAM_SYNC_TIMEOUT) {
        return 0;
    }
    if (auto ret = SdkStatus(sync, "Check completed hardware Notify")) {
        return ret;
    }
    submitted_ = false;
    notifyEnqueued_ = false;
    if (auto ret = SdkStatus(AclApi::AclrtSetDevice(static_cast<int32_t>(userId_)), "Select A3 completion device")) {
        return ret;
    }
    RdmaAicpuOut output{};
    if (auto ret = AclApi::AclrtMemcpy(&output, sizeof(output), output_, sizeof(output), ACL_MEMCPY_DEVICE_TO_HOST)) {
        return SdkStatus(ret, "Read AICPU RDMA result");
    }
    GEN_ASSERT_MSG_RETURN(output.posted == pendingWqes_ && output.doorbellRet == 0 && output.dbInfo != 0,
                          "AICPU RDMA post failed, device(" << logicId_ << "), posted(" << output.posted
                                                           << "), doorbell ret(" << output.doorbellRet << ")",
                          GEN_DEVICE_ERROR);
    return 1;
}

Result DeviceAicpuTransfer::Quiesce() noexcept
{
    if (!submitted_) {
        return GEN_OK;
    }
    const auto &api = AicpuApi::Get();
    auto status = api.streamSync(stream_, CLEANUP_TIMEOUT_MS);
    if (status == 0 && notifyEnqueued_) {
        submitted_ = false;
        notifyEnqueued_ = false;
        return GEN_OK;
    }
    if (status != 0) {
        int32_t state = STREAM_PENDING;
        if (api.streamQuery(stream_, &state) != 0 || state != STREAM_COMPLETE) {
            return SdkStatus(status, "Drain AICPU RDMA stream");
        }
    }
    // A failed Notify doesn't prove the raw doorbell SQ has stopped writing to the QP.
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(CLEANUP_TIMEOUT_MS);
    do {
        halSqCqQueryInfo request{};
        request.type = DRV_NORMAL_TYPE;
        request.sqId = sqId_;
        request.prop = DRV_SQCQ_PROP_SQ_TAIL;
        if (auto ret = SdkStatus(api.querySq(logicId_, &request), "Query AICPU doorbell SQ tail")) {
            return ret;
        }
        auto tail = request.value[0];
        request.prop = DRV_SQCQ_PROP_SQ_HEAD;
        if (auto ret = SdkStatus(api.querySq(logicId_, &request), "Query AICPU doorbell SQ head")) {
            return ret;
        }
        if (tail == request.value[0]) {
            submitted_ = false;
            return GEN_OK;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < deadline);
    GEN_LOG_ERROR("Timed out draining AICPU doorbell SQ(" << sqId_ << "), device(" << logicId_ << ")");
    return GEN_DEVICE_ERROR;
}

Result DeviceAicpuTransfer::Release() noexcept
{
    const auto &api = AicpuApi::Get();
    auto release = [](void *&resource, auto free, const char *operation) {
        if (resource == nullptr) {
            return GEN_OK;
        }
        auto result = SdkStatus(free(resource), operation);
        if (result == GEN_OK) {
            resource = nullptr;
        }
        return result;
    };
    if (drainBuffer_ != nullptr || doorbellStream_ != nullptr || stream_ != nullptr) {
        if (auto ret = SdkStatus(AclApi::AclrtSetDevice(static_cast<int32_t>(userId_)), "Select A3 cleanup device")) {
            return ret;
        }
    }
    if (drainMr_ != nullptr) {
        if (auto ret = SdkStatus(HccpApi::RaDeregisterMr(rdev_, drainMr_), "Deregister A3 Drain source")) {
            return ret;
        }
        drainMr_ = nullptr;
    }
    if (auto ret = release(drainBuffer_, AclApi::AclrtFree, "Free A3 Drain source")) {
        return ret;
    }
    if (auto ret = release(doorbellStream_, api.destroyStream, "Destroy AICPU doorbell stream")) {
        return ret;
    }
    if (auto ret = release(stream_, api.destroyStream, "Destroy AICPU RDMA stream")) {
        return ret;
    }
    if (auto ret = release(completion_, api.destroyEvent, "Destroy fenced RDMA completion event")) {
        return ret;
    }
    if (auto ret = release(notify_, api.destroyNotify, "Destroy AICPU RDMA Notify")) {
        return ret;
    }
    if (auto ret = release(output_, AclApi::AclrtFree, "Free AICPU RDMA result")) {
        return ret;
    }
    if (auto ret = release(descriptor_, AclApi::AclrtFree, "Free AICPU RDMA descriptor")) {
        return ret;
    }
    if (auto ret = release(binary_, api.unload, "Unload MF AICPU binary")) {
        return ret;
    }
    deviceQp_ = 0;
    return GEN_OK;
}
} // namespace ock::openDCC::verbs
