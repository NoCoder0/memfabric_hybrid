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
#include "odcc_pp_genetty.h"

#include <arpa/inet.h>
#include <sys/mman.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <thread>

#include "genetty_types.h"

namespace ock {
namespace openDCC {
namespace {
constexpr char PP_VENDOR[] = "kunpeng_ub";     /* vendor used to init the genetty library */
constexpr uint32_t PP_MAX_INFO_LENGTH = 65536; /* max length of the exchanged info */
constexpr uint32_t PP_PINGPONG_TIMES = 10;     /* repeat times of the pingpong */
constexpr uint32_t PP_PINGPONG_BATCH = 2;      /* read and write in one round */
} // namespace

void SubCommandPp::SetRules() noexcept
{
    /* param rules */
    paramRules_[PP_PARAM_SERVER] =
        Param(PP_PARAM_SERVER, PDT_STR_ENUM, false, PP_SERVER_FALSE, PP_SERVER_ENUMS, "run as a server or a client");
    paramRules_[PP_PARAM_TYPE] = Param(PP_PARAM_TYPE, PDT_STR_ENUM, false, PP_TYPE_ROCE, PP_TYPE_ENUMS,
                                       "transport type of the ping-pong, roce or ub");
    paramRules_[PP_PARAM_IP] = Param(PP_PARAM_IP, PDT_STR, false, PP_DEFAULT_IP, "", "ip to listen or connect");

    paramRules_[PP_PARAM_PORT] =
        Param(PP_PARAM_PORT, PDT_INT64, false, PP_DEFAULT_PORT, 1, UINT16_MAX, "port to listen or connect");

    paramRules_[PP_PARAM_DETAIL] =
        Param(PP_PARAM_DETAIL, PDT_STR_ENUM, false, PP_DETAIL_FALSE, PP_DETAIL_ENUMS, "print detail info or not");

    /* example */
    examples_.push_back(std::string(PROGRAM_NAME) + " " + SUB_CMD_PP +
                        " --type=roce --server=true --ip=127.0.0.1 --port=9010 --detail=true");

    examples_.push_back(std::string(PROGRAM_NAME) + " " + SUB_CMD_PP + " --type=roce --ip=127.0.0.1 --port=9010");
}

int SubCommandPp::DoInitialize() noexcept
{
    isServer_ = paramRules_[PP_PARAM_SERVER].strRule.value == PP_SERVER_TRUE;
    detail_ = paramRules_[PP_PARAM_DETAIL].strRule.value == PP_DETAIL_TRUE;
    type_ = paramRules_[PP_PARAM_TYPE].strRule.value;
    ip_ = paramRules_[PP_PARAM_IP].strRule.value;
    port_ = static_cast<uint16_t>(paramRules_[PP_PARAM_PORT].int64Rule.value);
    return 0;
}

int SubCommandPp::DoExecute() noexcept
{
    /* step1: create socket according to isServer_ */
    if (CreateSocket() != 0) {
        DestroySocket();
        return -1;
    }

    /* step2: create genetty */
    if (CreateGenetty() != 0) {
        DestroyGenetty();
        DestroySocket();
        return -1;
    }

    /* step3: exchange genetty info, i.e. export/send to peer/receive from peer/import */
    if (ExchangeGenettyInfo() != 0) {
        DestroyGenetty();
        DestroySocket();
        return -1;
    }

    /* step4: create local memory and exchange memory info with peer */
    if (CreateLocalMemory() != 0) {
        DestroyGenetty();
        DestroySocket();
        return -1;
    }

    if (ExchangeMemoryInfo() != 0) {
        DestroyLocalMemory();
        DestroyGenetty();
        DestroySocket();
        return -1;
    }

    /* step5: do pingpong */
    auto result = PingPong();

    /* step6: destroy local memory, genetty and socket */
    DestroyLocalMemory();
    DestroyGenetty();
    DestroySocket();

    return result;
}

int SubCommandPp::CreateSocket() noexcept
{
    /* for server */
    if (isServer_) {
        server_ = new (std::nothrow) SocketServer();
        if (server_ == nullptr) {
            std::cout << "Create socket server failed, probably out of memory" << std::endl;
            return -1;
        }

        std::cout << "Listening on " << ip_ << ":" << port_ << " ..." << std::endl;
        if (server_->ListenAndAccept(ip_, port_) != 0) {
            std::cout << "Listen and accept failed, ip(" << ip_ << "), port(" << port_ << "), errno(" << errno << ")"
                      << std::endl;
            return -1;
        }

        std::cout << "Accepted one client" << std::endl;
        return 0;
    }

    /* for client */
    client_ = new (std::nothrow) SocketClient();
    if (client_ == nullptr) {
        std::cout << "Create socket client failed, probably out of memory" << std::endl;
        return -1;
    }

    if (client_->Connect(ip_, port_) != 0) {
        std::cout << "Connect failed, ip(" << ip_ << "), port(" << port_ << "), errno(" << errno << ")" << std::endl;
        return -1;
    }

    std::cout << "Connected to " << ip_ << ":" << port_ << std::endl;
    return 0;
}

int SubCommandPp::CreateGenetty() noexcept
{
    /* step1: init the genetty library with the protocol of the transport type */
    PROTOCOL protocol = type_ == PP_TYPE_UB ? GEN_PROT_HOST_URMA : GEN_PROT_HOST_RDMA;
    auto result = genetty_init(protocol, PP_VENDOR, 0);
    if (result != GEN_OK) {
        std::cout << "Init genetty failed, type(" << type_ << "), result(" << result << ")" << std::endl;
        return -1;
    }

    /* step2: get context using get by ip mask */
    auto genettyType = type_ == PP_TYPE_UB ? HOST_URMA_GENETTY : HOST_RDMA_GENETTY;
    context_ = genetty_context_get_by_ip(genettyType, ip_.c_str(), 0);
    if (context_ == nullptr) {
        std::cout << "Get context failed, type(" << type_ << "), ip(" << ip_ << ")" << std::endl;
        genetty_uninit(0);
        return -1;
    }

    /* step3: create the cq for the genetty */
    genetty_cq_options_t cqOptions{};
    genetty_cq_options_init(&cqOptions);
    cqOptions.context = context_;
    cq_ = genetty_cq_create(&cqOptions);
    if (cq_ == nullptr) {
        std::cout << "Create cq failed, queue depth(" << cqOptions.queue_depth << ")" << std::endl;
        genetty_context_return(context_, 0);
        context_ = nullptr;
        genetty_uninit(0);
        return -1;
    }

    /* step4: create the genetty with the cq */
    genetty_options_t options{};
    genetty_options_init(&options);
    options.cq_handle = cq_;
    genetty_ = genetty_create(&options);
    if (genetty_ == nullptr) {
        std::cout << "Create genetty failed, sq depth(" << options.sq_depth << ")" << std::endl;
        genetty_cq_destroy(cq_, 0);
        cq_ = nullptr;
        genetty_context_return(context_, 0);
        context_ = nullptr;
        genetty_uninit(0);
        return -1;
    }

    std::cout << "Create genetty successfully" << std::endl;
    return 0;
}

int SubCommandPp::ExchangeGenettyInfo() noexcept
{
    /* step1: export the local link info */
    genetty_link_info_t local{};
    auto result = genetty_export(genetty_, 0, &local);
    if (result != GEN_OK || local.data == nullptr || local.length == 0) {
        std::cout << "Export genetty info failed, result(" << result << ")" << std::endl;
        return -1;
    }

    if (detail_) {
        std::cout << "-- Local link info: " << local << std::endl;
    }

    /* step2: send the local info to the peer, the length is sent first */
    auto sendBytes = [this](void *data, size_t size) -> bool {
        size_t sent = isServer_ ? server_->Send(data, size) : client_->Send(data, size);
        return sent == size;
    };

    uint32_t length = htonl(local.length);
    bool sent = sendBytes(&length, sizeof(length)) && sendBytes(local.data, local.length);
    if (!sent) {
        std::cout << "Send genetty info failed, length(" << local.length << "), errno(" << errno << ")" << std::endl;
        genetty_link_info_free(&local);
        return -1;
    }

    genetty_link_info_free(&local);

    /* step3: receive the peer info */
    auto receiveBytes = [this](void *data, size_t size) -> bool {
        size_t received = isServer_ ? server_->Receive(data, size) : client_->Receive(data, size);
        return received == size;
    };

    uint32_t peerLength = 0;
    if (!receiveBytes(&peerLength, sizeof(peerLength))) {
        std::cout << "Receive genetty info length failed, errno(" << errno << ")" << std::endl;
        return -1;
    }

    peerLength = ntohl(peerLength);
    if (peerLength == 0 || peerLength > PP_MAX_INFO_LENGTH) {
        std::cout << "Invalid peer info length(" << peerLength << ")" << std::endl;
        return -1;
    }

    std::unique_ptr<char[]> peerData(new (std::nothrow) char[peerLength]);
    if (peerData == nullptr) {
        std::cout << "Allocate peer info buffer failed, length(" << peerLength << ")" << std::endl;
        return -1;
    }

    if (!receiveBytes(peerData.get(), peerLength)) {
        std::cout << "Receive genetty info failed, length(" << peerLength << "), errno(" << errno << ")" << std::endl;
        return -1;
    }

    genetty_link_info_t peer{peerData.get(), peerLength};
    if (detail_) {
        std::cout << "-- Peer link info: " << peer << std::endl;
    }

    /* step4: import the peer info, then the qp is connected */
    result = genetty_import(genetty_, &peer, 0);
    if (result != GEN_OK) {
        std::cout << "Import genetty info failed, result(" << result << ")" << std::endl;
        return -1;
    }

    std::cout << "Exchange genetty info successfully" << std::endl;
    return 0;
}

int SubCommandPp::CreateLocalMemory() noexcept
{
    /* step1: malloc memory using mmap, allocate size is localSize_ */
    auto start = std::chrono::steady_clock::now();

    localAddress_ = mmap(nullptr, memorySize_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (localAddress_ == MAP_FAILED) {
        localAddress_ = nullptr;
        std::cout << "Allocate local memory failed, size(" << memorySize_ << "), errno(" << errno << ")" << std::endl;
        return -1;
    }

    /* step2: alloc physical memory by memset */
    std::memset(localAddress_, 0, memorySize_);

    /* step3: print allocate time */
    auto cost = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start);
    std::cout << "Create local memory successfully, address(" << localAddress_ << "), size(" << memorySize_
              << "), cost(" << cost.count() << "us)" << std::endl;
    return 0;
}

int SubCommandPp::ExchangeMemoryInfo() noexcept
{
    /* step1: register local memory using genetty api */
    genetty_memory_segment_t local{};
    local.type = MT_HOST_DRAM;
    local.address = reinterpret_cast<uint64_t>(localAddress_);
    local.size = memorySize_;
    auto result = genetty_memory_register(context_, &local, 0);
    if (result != GEN_OK) {
        std::cout << "Register memory failed, result(" << result << "), address(" << local.address << "), size("
                  << local.size << ")" << std::endl;
        return -1;
    }

    if (detail_) {
        std::cout << "-- Local memory info: " << local << std::endl;
    }

    /* step2: exchange the serialized memory info and import the peer memory */
    if (SendMemoryInfo(local) != 0) {
        return -1;
    }

    genetty_memory_segment_t peer{};
    if (ReceiveMemoryInfo(peer) != 0) {
        return -1;
    }

    remoteAddress_ = reinterpret_cast<void *>(peer.address);
    remoteRkey_ = peer.rkey;
    if (detail_) {
        std::cout << "-- Peer memory info: " << peer << std::endl;
    }

    std::cout << "Exchange memory info successfully, remote address(" << remoteAddress_ << "), remote size("
              << peer.size << "), remote rkey(" << peer.rkey << ")" << std::endl;
    return 0;
}

int SubCommandPp::SendMemoryInfo(genetty_memory_segment_t &local) noexcept
{
    auto sendBytes = [this](void *data, size_t size) -> bool {
        size_t sent = isServer_ ? server_->Send(data, size) : client_->Send(data, size);
        return sent == size;
    };

    uint32_t length = htonl(static_cast<uint32_t>(sizeof(local)));
    const bool sent = sendBytes(&length, sizeof(length)) && sendBytes(&local, sizeof(local));
    if (!sent) {
        std::cout << "Send memory info failed, length(" << sizeof(local) << "), errno(" << errno << ")" << std::endl;
        return -1;
    }
    return 0;
}

int SubCommandPp::ReceiveMemoryInfo(genetty_memory_segment_t &peer) noexcept
{
    auto receiveBytes = [this](void *data, size_t size) -> bool {
        size_t received = isServer_ ? server_->Receive(data, size) : client_->Receive(data, size);
        return received == size;
    };

    uint32_t length = 0;
    if (!receiveBytes(&length, sizeof(length))) {
        std::cout << "Receive memory info length failed, errno(" << errno << ")" << std::endl;
        return -1;
    }

    length = ntohl(length);
    if (length != sizeof(genetty_memory_segment_t)) {
        std::cout << "Invalid peer memory info length(" << length << "), expect("
                  << sizeof(genetty_memory_segment_t) << ")" << std::endl;
        return -1;
    }

    if (!receiveBytes(&peer, sizeof(peer))) {
        std::cout << "Receive memory info failed, length(" << length << "), errno(" << errno << ")" << std::endl;
        return -1;
    }
    return 0;
}

int SubCommandPp::RegisterPingPongBuffers(char *writeAddr, char *readAddr, genetty_memory_segment_t &writeSeg,
                                          genetty_memory_segment_t &readSeg) noexcept
{
    writeSeg.type = MT_HOST_DRAM;
    writeSeg.address = reinterpret_cast<uint64_t>(writeAddr);
    writeSeg.size = memorySize_;
    auto result = genetty_memory_register(context_, &writeSeg, 0);
    if (result != GEN_OK) {
        std::cout << "Register write buffer failed, result(" << result << "), address(" << writeSeg.address
                  << "), size(" << writeSeg.size << ")" << std::endl;
        return -1;
    }

    readSeg = writeSeg;
    readSeg.address = reinterpret_cast<uint64_t>(readAddr);
    result = genetty_memory_register(context_, &readSeg, 0);
    if (result != GEN_OK) {
        std::cout << "Register read buffer failed, result(" << result << "), address(" << readSeg.address << "), size("
                  << readSeg.size << ")" << std::endl;
        (void)genetty_memory_unregister(context_, &writeSeg, 0);
        return -1;
    }

    writeLkey_ = writeSeg.lkey;
    readLkey_ = readSeg.lkey;
    return 0;
}

int SubCommandPp::PostPingPongOp(void *localAddress, uint32_t lkey, genetty_op_type_t opType, uint64_t usrCtx) noexcept
{
    genetty_batch_op_data_t opData{};
    opData.laddress = localAddress;
    opData.lsize = static_cast<uint32_t>(memorySize_);
    opData.lkey = lkey;
    opData.raddress = remoteAddress_;
    opData.rsize = static_cast<uint32_t>(memorySize_);
    opData.rkey = remoteRkey_;

    genetty_batch_op_options_t options{};
    options.op_type = opType;
    options.signal = 1;
    options.kick_db = 1;
    options.usr_ctx = usrCtx;

    auto result = genetty_batch_post(genetty_, &opData, 1, &options);
    if (result != GEN_OK) {
        std::cout << "Post failed, op type(" << static_cast<int32_t>(opType) << "), usr ctx(" << usrCtx << "), result("
                  << result << ")" << std::endl;
        return -1;
    }

    return 0;
}

int SubCommandPp::WaitPingPongCompletion(uint32_t repeat, int32_t expected) noexcept
{
    int32_t totalPolled = 0;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    while (totalPolled < expected) {
        genetty_cq_wc_t wc[PP_PINGPONG_BATCH]{};
        auto polled = genetty_cq_poll(cq_, expected - totalPolled, wc, 0);
        if (polled < 0) {
            std::cout << "Poll cq failed, repeat(" << repeat << "), result(" << polled << ")" << std::endl;
            return -1;
        }

        for (int32_t i = 0; i < polled; i++) {
            if (wc[i].status != OPS_SUCCESS) {
                std::cout << "Poll cq got error status, repeat(" << repeat << "), index(" << i << "), status("
                          << static_cast<uint32_t>(wc[i].status) << ")" << std::endl;
                return -1;
            }
        }

        totalPolled += polled;
        if (totalPolled < expected) {
            if (std::chrono::steady_clock::now() >= deadline) {
                std::cout << "Poll cq timeout, repeat(" << repeat << "), polled(" << totalPolled << ")" << std::endl;
                return -1;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
    }

    return 0;
}

int SubCommandPp::CheckPingPongBuffer(const char *writeBuffer, const char *readBuffer, size_t size,
                                      uint32_t repeat) noexcept
{
    if (std::memcmp(writeBuffer, readBuffer, size) == 0) {
        return 0;
    }

    size_t mismatch = 0;
    for (; mismatch < size; mismatch++) {
        if (writeBuffer[mismatch] != readBuffer[mismatch]) {
            break;
        }
    }

    std::cout << "Compare pingpong buffer mismatch, repeat(" << repeat << "), index(" << mismatch << "), write("
              << static_cast<uint32_t>(writeBuffer[mismatch]) << "), read("
              << static_cast<uint32_t>(readBuffer[mismatch]) << ")" << std::endl;
    return -1;
}

int SubCommandPp::PingPong() noexcept
{
    /* step0: allocate two buffers with size memorySize_, one for write data and one for read data */
    std::unique_ptr<char[]> writeBuffer(new (std::nothrow) char[memorySize_]);
    std::unique_ptr<char[]> readBuffer(new (std::nothrow) char[memorySize_]);
    if (writeBuffer == nullptr || readBuffer == nullptr) {
        std::cout << "Allocate pingpong buffer failed, size(" << memorySize_ << ")" << std::endl;
        return -1;
    }

    /* step1: register the local buffers used by the rdma operations */
    genetty_memory_segment_t writeSeg{};
    genetty_memory_segment_t readSeg{};
    if (RegisterPingPongBuffers(writeBuffer.get(), readBuffer.get(), writeSeg, readSeg) != 0) {
        return -1;
    }

    /* repeat step2 to step4 10 times */
    auto dataSize = static_cast<size_t>(memorySize_);
    for (uint32_t repeat = 0; repeat < PP_PINGPONG_TIMES; repeat++) {
        std::memset(writeBuffer.get(), static_cast<int>('a' + repeat), dataSize);
        std::memset(readBuffer.get(), 0, dataSize);

        /* step2: write then read the peer memory */
        if (PostPingPongOp(writeBuffer.get(), writeLkey_, OP_WRITE, repeat) != 0) {
            return -1;
        }
        if (PostPingPongOp(readBuffer.get(), readLkey_, OP_READ, repeat) != 0) {
            return -1;
        }

        /* step3: wait for both operations to complete */
        if (WaitPingPongCompletion(repeat, static_cast<int32_t>(PP_PINGPONG_BATCH)) != 0) {
            return -1;
        }

        /* step4: compare the write and read buffer */
        if (CheckPingPongBuffer(writeBuffer.get(), readBuffer.get(), dataSize, repeat) != 0) {
            return -1;
        }
    }

    (void)genetty_memory_unregister(context_, &writeSeg, 0);
    (void)genetty_memory_unregister(context_, &readSeg, 0);

    std::cout << "Pingpong successfully, times(" << PP_PINGPONG_TIMES << ")" << std::endl;
    return 0;
}

void SubCommandPp::DestroyGenetty() noexcept
{
    if (genetty_ != nullptr) {
        genetty_destroy(genetty_, 0);
        genetty_ = nullptr;
    }

    if (cq_ != nullptr) {
        genetty_cq_destroy(cq_, 0);
        cq_ = nullptr;
    }

    if (context_ != nullptr) {
        genetty_context_return(context_, 0);
        context_ = nullptr;
    }

    genetty_uninit(0);
}

void SubCommandPp::DestroySocket() noexcept
{
    if (client_ != nullptr) {
        client_->Close();
        delete client_;
        client_ = nullptr;
    }

    if (server_ != nullptr) {
        server_->Close();
        delete server_;
        server_ = nullptr;
    }
}

void SubCommandPp::DestroyLocalMemory() noexcept
{
    if (localAddress_ != nullptr) {
        (void)munmap(localAddress_, memorySize_);
        localAddress_ = nullptr;
    }
}
} // namespace openDCC
} // namespace ock
