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
#include "hcc_types.h"

#include <charconv>
#include <sys/time.h>

#include "client_server/hcc_server_client.h"
#include "client_server/hcc_server_o2o_communicator.h"
#include "genetty.h"
#include "common/genetty_timer_manager.h"
#include "peer2peer/hcc_o2o_communicator.h"

namespace ock {
namespace openDCC {
bool ParseUint64(const std::string &text, uint64_t &value) noexcept
{
    if (text.empty()) {
        return false;
    }

    uint64_t parsed = 0;
    auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size()) {
        return false;
    }

    value = parsed;
    return true;
}

HccCommunicatorOptions MakeCommunicatorOptions(const hcc_server_options_t &options, PROTOCOL protocol,
                                               const std::string &vendor) noexcept
{
    HccCommunicatorOptions commOptions{};
    commOptions.protocol = protocol;
    commOptions.vendor = vendor;
    const hcc_options_t &common = options.options;
    commOptions.ip = options.ip;
    commOptions.port = options.port;
    commOptions.endPort = options.end_port;
    commOptions.autoFindPort = options.auto_find_port;
    commOptions.dontListen = options.dont_listen;
    commOptions.cqOptions.enableProfiling = common.enable_profiling != 0;
    commOptions.cqOptions.mode = common.mode;
    /* the public device_selection union has no discriminator, a small value is treated as device index */
    const uintptr_t ipMaskAddr = reinterpret_cast<uintptr_t>(common.device_selection.ip_mask);
    if (ipMaskAddr > UINT16_MAX) {
        commOptions.cqOptions.ipMask = common.device_selection.ip_mask;
    } else {
        commOptions.cqOptions.deviceIndex = common.device_selection.device_index;
    }
    commOptions.cqOptions.cqCountPerDevice = common.cq_count_per_device;
    commOptions.cqOptions.cqCallback = common.cq_callback;
    commOptions.cqOptions.cqDepth = common.cq_depth;
    commOptions.cqOptions.cqEventPoll = common.cq_event_poll;
    commOptions.cqOptions.postWrForWriteImm = common.post_wr_for_write_imm;
    commOptions.cqOptions.tunnelRqDepth = common.tunnel_rq_depth;
    commOptions.tunnelServiceLevel = common.tunnel_service_level;
    commOptions.tunnelSqDepth = common.tunnel_sq_depth;
    commOptions.tunnelTimeoutFactor = common.tunnel_timeout_factor;
    commOptions.linksCountPerTunnel = common.links_count_per_tunnel;
    commOptions.flags = common.flags;
    return commOptions;
}

std::ostream &operator<<(std::ostream &os, const hcc_server_options_t &options) noexcept
{
    const hcc_options_t &common = options.options;
    os << "hcc server options [ip: " << options.ip << ", port: " << options.port
       << ", end port: " << options.end_port << ", auto find port: " << options.auto_find_port
       << ", dont listen: " << options.dont_listen << ", enable profiling: " << common.enable_profiling
       << ", mode: " << static_cast<int32_t>(common.mode)
       << ", device selection: {device index: " << common.device_selection.device_index
       << ", ip mask: " << static_cast<const void *>(common.device_selection.ip_mask) << "}"
       << ", cq count per device: " << common.cq_count_per_device
       << ", cq callback: " << (common.cq_callback != nullptr) << ", cq depth: " << common.cq_depth
       << ", cq event poll: " << common.cq_event_poll << ", post wr for write imm: " << common.post_wr_for_write_imm
       << ", tunnel service level: " << common.tunnel_service_level << ", tunnel sq depth: " << common.tunnel_sq_depth
       << ", tunnel rq depth: " << common.tunnel_rq_depth << ", tunnel timeout factor: " << common.tunnel_timeout_factor
       << ", links count per tunnel: " << common.links_count_per_tunnel << ", flags: " << common.flags << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const HccCqOptions &options) noexcept
{
    os << "hcc cq options [enable profiling: " << options.enableProfiling
       << ", mode: " << static_cast<int32_t>(options.mode) << ", ip mask: " << options.ipMask
       << ", device index: " << options.deviceIndex << ", cq count per device: " << options.cqCountPerDevice
       << ", cq callback: " << (options.cqCallback != nullptr) << ", cq depth: " << options.cqDepth
       << ", cq event poll: " << options.cqEventPoll << ", post wr for write imm: " << options.postWrForWriteImm
       << ", tunnel rq depth: " << options.tunnelRqDepth << "]";
    return os;
}

std::ostream &operator<<(std::ostream &os, const HccCommunicatorOptions &options) noexcept
{
    os << "hcc communicator options [protocol: " << options.protocol << ", vendor: " << options.vendor
       << ", ip: " << options.ip << ", port: " << options.port
       << ", end port: " << options.endPort << ", auto find port: " << options.autoFindPort
       << ", dont listen: " << options.dontListen << ", " << options.cqOptions
       << ", tunnel service level: " << options.tunnelServiceLevel << ", tunnel sq depth: " << options.tunnelSqDepth
       << ", tunnel timeout factor: " << options.tunnelTimeoutFactor
       << ", links count per tunnel: " << options.linksCountPerTunnel << ", flags: " << options.flags << "]";
    return os;
}

std::atomic<uint64_t> HccCommunicator::NEXT_ID{0};

Result Hcc::Init(const HccInitOptions &options) noexcept
{
    HCC_ASSERT_MSG_RETURN(options.protocol != 0, "Init hcc failed as protocol is 0", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(!options.vendor.empty(), "Init hcc failed as vendor is empty", HCC_INVALID_PARAM);

    /* step1: take lock and check init */
    std::lock_guard<std::mutex> lock(mutex_);
    if (inited_) {
        HCC_LOG_DEBUG("Hcc already inited");
        return HCC_OK;
    }

    /* step2: call genetty api to init genetty */
    int32_t result = ::genetty_init(options.protocol, options.vendor.c_str(), options.flags);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Init hcc failed as genetty init failed, protocol("
                      << options.protocol << "), vendor(" << options.vendor << "), result(" << result << ")");
        return result;
    }

    /* step3: start the timer manager */
    Result timerResult = TimerManager::Instance().Start();
    if (timerResult != HCC_OK) {
        HCC_LOG_ERROR("Init hcc failed as start timer manager failed, result(" << timerResult << ")");
        ::genetty_uninit(options.flags);
        return timerResult;
    }

    /* step4: mark inited, the tcp server is owned and started by each server communicator */
    protocol_.store(options.protocol, std::memory_order_release);
    vendor_ = options.vendor;
    inited_ = true;
    return HCC_OK;
}

void Hcc::Uninit(uint32_t flags) noexcept
{
    /* step1: take lock */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_DEBUG("Hcc is not inited");
        return;
    }

    /* step2: stop the timer manager */
    TimerManager::Instance().Stop();

    /* step3: call genetty api to uninit genetty */
    ::genetty_uninit(flags);

    /* step4: clean 2 maps, the tcp server of each communicator is stopped by its destructor */
    p2pCommunicators_.clear();
    svrCommunicators_.clear();

    /* step5: mark un-inited */
    protocol_.store(0, std::memory_order_release);
    vendor_.clear();
    inited_ = false;
}

Result Hcc::CreateP2PCommunicator(const HccCommunicatorOptions &options, hcc_server_t *out) noexcept
{
    /* step1: check param */
    if (out == nullptr) {
        HCC_LOG_ERROR("Create p2p communicator failed as out is null");
        return HCC_INVALID_PARAM;
    }

    /* step2: check inited */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_ERROR("Create p2p communicator failed as hcc is not inited");
        return HCC_NOT_INITIALIZED;
    }

    /* step3: create HccO2OCommunicator */
    auto concrete = mf::MakeRef<HccO2OCommunicator>();
    if (concrete == nullptr) {
        HCC_LOG_ERROR("Create p2p communicator failed as allocate communicator failed");
        return HCC_MALLOC_FAILED;
    }
    HccCommunicatorPtr communicator = concrete.Get();

    /* step4: call init */
    Result result = communicator->Init(options);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Create p2p communicator failed as init failed, result(" << result << ")");
        return result;
    }

    /* step5: add p2pCommunicators_ map */
    auto raw = communicator.Get();
    p2pCommunicators_[reinterpret_cast<uintptr_t>(raw)] = communicator;

    /* step6: increase ref and assign to out */
    raw->IncreaseRef();
    *out = raw;

    return HCC_OK;
}

Result Hcc::LookupP2PCommunicator(hcc_server_t h, HccCommunicatorPtr &out) noexcept
{
    /* step1: check param */
    if (h == nullptr) {
        HCC_LOG_ERROR("Lookup p2p communicator failed as handle is null");
        return HCC_INVALID_PARAM;
    }

    /* step2: check inited */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_ERROR("Lookup p2p communicator failed as hcc is not inited, handle(" << h << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step3: lookup p2pCommunicators_ */
    auto it = p2pCommunicators_.find(reinterpret_cast<uintptr_t>(h));
    if (it == p2pCommunicators_.end()) {
        HCC_LOG_ERROR("Lookup p2p communicator failed as handle(" << h << ") not found");
        return HCC_NOT_FOUND;
    }

    /* step4: assign to out */
    out = it->second;
    return HCC_OK;
}

void Hcc::DestroyP2PCommunicator(hcc_server_t h, uint32_t flags) noexcept
{
    /* step1: check param */
    if (h == nullptr) {
        HCC_LOG_ERROR("Destroy p2p communicator failed as handle is null");
        return;
    }

    /* step2: check inited */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_ERROR("Destroy p2p communicator failed as hcc is not inited, handle(" << h << ")");
        return;
    }

    /* step3: lookup p2pCommunicators_ */
    auto it = p2pCommunicators_.find(reinterpret_cast<uintptr_t>(h));
    if (it == p2pCommunicators_.end()) {
        HCC_LOG_ERROR("Destroy p2p communicator failed as handle(" << h << ") not found");
        return;
    }

    /* step4: call uninit of communicator */
    it->second->UnInit(flags);

    /* step5: remove from p2pCommunicators_ and decrease ref */
    p2pCommunicators_.erase(it);
    static_cast<HccCommunicator *>(h)->DecreaseRef();
}

Result Hcc::CreateServerCommunicator(const HccCommunicatorOptions &options, hcc_server_t *out) noexcept
{
    /* step1: check param */
    if (out == nullptr) {
        HCC_LOG_ERROR("Create server communicator failed as out is null");
        return HCC_INVALID_PARAM;
    }

    /* step2: check inited */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_ERROR("Create server communicator failed as hcc is not inited");
        return HCC_NOT_INITIALIZED;
    }

    /* step3: create HccServerO2OCommunicator */
    auto concrete = mf::MakeRef<HccServerO2OCommunicator>();
    if (concrete == nullptr) {
        HCC_LOG_ERROR("Create server communicator failed as allocate communicator failed");
        return HCC_MALLOC_FAILED;
    }
    HccCommunicatorPtr communicator = concrete.Get();

    /* step4: call init */
    Result result = communicator->Init(options);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Create server communicator failed as init failed, result(" << result << ")");
        return result;
    }

    /* step5: add svrCommunicators_ map */
    auto raw = communicator.Get();
    svrCommunicators_[reinterpret_cast<uintptr_t>(raw)] = communicator;

    /* step6: increase ref and assign to out */
    raw->IncreaseRef();
    *out = raw;

    return HCC_OK;
}

Result Hcc::LookupServerCommunicator(hcc_server_t h, HccCommunicatorPtr &out) noexcept
{
    /* step1: check param */
    if (h == nullptr) {
        HCC_LOG_ERROR("Lookup server communicator failed as handle is null");
        return HCC_INVALID_PARAM;
    }

    /* step2: check inited */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_ERROR("Lookup server communicator failed as hcc is not inited, handle(" << h << ")");
        return HCC_NOT_INITIALIZED;
    }

    /* step3: lookup svrCommunicators_ */
    auto it = svrCommunicators_.find(reinterpret_cast<uintptr_t>(h));
    if (it == svrCommunicators_.end()) {
        HCC_LOG_ERROR("Lookup server communicator failed as handle(" << h << ") not found");
        return HCC_NOT_FOUND;
    }

    /* step4: assign to out */
    out = it->second;
    return HCC_OK;
}

void Hcc::DestroyServerCommunicator(hcc_server_t h, uint32_t flags) noexcept
{
    /* step1: check param */
    if (h == nullptr) {
        HCC_LOG_ERROR("Destroy server communicator failed as handle is null");
        return;
    }

    /* step2: check inited */
    std::lock_guard<std::mutex> lock(mutex_);
    if (!inited_) {
        HCC_LOG_ERROR("Destroy server communicator failed as hcc is not inited, handle(" << h << ")");
        return;
    }

    /* step3: lookup svrCommunicators_ */
    auto it = svrCommunicators_.find(reinterpret_cast<uintptr_t>(h));
    if (it == svrCommunicators_.end()) {
        HCC_LOG_ERROR("Destroy server communicator failed as handle(" << h << ") not found");
        return;
    }

    /* step4: call uninit of communicator */
    it->second->UnInit(flags);

    /* step5: remove from svrCommunicators_ and decrease ref */
    svrCommunicators_.erase(it);
    static_cast<HccCommunicator *>(h)->DecreaseRef();
}

/**********************************************************************/
Result HccContext2MemSegMap::LookupNoLock(genetty_context_t context, hcc_mem_segment_t &seg) noexcept
{
    auto it = segments_.find(context);
    if (it == segments_.end()) {
        HCC_LOG_ERROR("Lookup segment failed as context(" << context << ") not found");
        return HCC_NOT_FOUND;
    }

    auto segIt = it->second.find(seg.address);
    if (segIt == it->second.end()) {
        HCC_LOG_ERROR("Lookup segment failed as address(" << seg.address << ") not found, context(" << context << ")");
        return HCC_NOT_FOUND;
    }

    seg = segIt->second;
    return HCC_OK;
}

Result HccContext2MemSegMap::PutNoLock(genetty_context_t context, const hcc_mem_segment_t &seg) noexcept
{
    auto result = segments_[context].emplace(seg.address, seg);
    if (!result.second) {
        HCC_LOG_INFO("Put segment failed as segment already exists, context(" << context << "), address(" << seg.address
                                                                              << "), size(" << seg.size << ")");
    }

    return HCC_OK;
}

Result HccContext2MemSegMap::RemoveNoLock(genetty_context_t context, hcc_mem_segment_t &seg) noexcept
{
    auto it = segments_.find(context);
    if (it == segments_.end()) {
        HCC_LOG_INFO("Remove segment failed as context(" << context << ") not found");
        return HCC_NOT_FOUND;
    }

    auto segIt = it->second.find(seg.address);
    if (segIt == it->second.end()) {
        HCC_LOG_INFO("Remove segment failed as address(" << seg.address << ") not found, context(" << context << ")");
        return HCC_NOT_FOUND;
    }

    seg = segIt->second;
    it->second.erase(segIt);
    if (it->second.empty()) {
        segments_.erase(it);
    }

    return HCC_OK;
}

void HccCommunicator::GenId() noexcept
{
    /* step1: get current time in microseconds */
    struct timeval tv{};
    (void)::gettimeofday(&tv, nullptr);
    uint64_t nowUs = static_cast<uint64_t>(tv.tv_sec) * 1000000ULL + static_cast<uint64_t>(tv.tv_usec);

    /* step2: compose id_ with time and increased NEXT_ID */
    id_ = nowUs + NEXT_ID.fetch_add(1, std::memory_order_relaxed);
}

} // namespace openDCC
} // namespace ock
