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
#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>
#include <array>
#include <cstring>
#include <deque>
#include <thread>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "hcc.h"
#include "hcc_p2p.h"
#include "genetty.h"
#include "mf_opendcc_config.h"
#include "compose_transport_manager.h"
#include "dl_opendcc_api.h"
#include "dl_api.h"
#define private   public
#define protected public
#include "host_rdma_opendcc_transport_manager.h"
#include "device_rdma_opendcc_transport_manager.h"
#include "hybm_entity_factory.h"
#include "hybm_conn_based_segment.h"
#include "hybm_va_manager.h"
#include "smem_bm_entry_manager.h"
#undef private
#undef protected

extern bool g_smemBmInited;

using namespace ock::mf;

namespace {
struct MockQueue {
    std::deque<genetty_cq_wc_t> completions;
    bool imported = false;
};
int posted = 0;
int failAfter = -1;
int stopped = 0;
bool stall = false;
bool stopFailure = false;
int deregisterFailures = 0;
int Init(PROTOCOL, const char *, uint32_t)
{
    return GEN_OK;
}
void Uninit(uint32_t) {}
genetty_context_t Context(genetty_type_t, char *, uint32_t)
{
    return reinterpret_cast<void *>(1);
}
void ReturnContext(genetty_context_t, uint32_t) {}
genetty_cq_t CreateCq(genetty_cq_options_t *)
{
    return new MockQueue;
}
void DestroyCq(genetty_cq_t cq, uint32_t)
{
    delete static_cast<MockQueue *>(cq);
}
genetty_t CreateQp(genetty_options_t *options)
{
    return options->cq_handle;
}
void DestroyQp(genetty_t, uint32_t) {}
int Import(genetty_t qp, genetty_link_info_t *, uint32_t)
{
    auto queue = static_cast<MockQueue *>(qp);
    if (queue->imported) {
        return GEN_ERROR;
    }
    queue->imported = true;
    return GEN_OK;
}
int Export(genetty_t, uint32_t, genetty_link_info_t *info)
{
    info->data = static_cast<char *>(std::malloc(4));
    std::memcpy(info->data, "link", 4);
    info->length = 4;
    return GEN_OK;
}
int Register(genetty_context_t, genetty_memory_segment_t *segment, uint32_t)
{
    segment->lkey = 11;
    segment->rkey = 12;
    return GEN_OK;
}
int Unregister(genetty_context_t, genetty_memory_segment_t *, uint32_t)
{
    if (deregisterFailures > 0) {
        --deregisterFailures;
        return GEN_DEVICE_ERROR;
    }
    return GEN_OK;
}
int Stop(genetty_t)
{
    ++stopped;
    return stopFailure ? GEN_DEVICE_ERROR : GEN_OK;
}
int Post(genetty_t qp, genetty_batch_op_data_t *data, uint32_t count, genetty_batch_op_options_t *options)
{
    EXPECT_EQ(count, 1U);
    if (posted++ == failAfter) {
        return GEN_POST_FAILED;
    }
    if (options->op_type == OP_WRITE) {
        std::memcpy(data->raddress, data->laddress, data->lsize);
    } else {
        std::memcpy(data->laddress, data->raddress, data->lsize);
    }
    static_cast<MockQueue *>(qp)->completions.push_back({OPS_SUCCESS, options->op_type, 1, options->usr_ctx});
    return GEN_OK;
}
int Poll(genetty_cq_t cq, int32_t, genetty_cq_wc_t *wc, uint32_t)
{
    auto &queue = static_cast<MockQueue *>(cq)->completions;
    if (stall || queue.empty()) {
        return 0;
    }
    *wc = queue.front();
    queue.pop_front();
    return 1;
}

class HccP2pTest : public testing::Test {
protected:
    void SetUp() override
    {
        posted = stopped = 0;
        failAfter = -1;
        deregisterFailures = 0;
        stall = stopFailure = false;
        MOCKER(genetty_init).stubs().will(invoke(Init));
        MOCKER(genetty_uninit).stubs().will(invoke(Uninit));
        MOCKER(genetty_context_get_by_ip).stubs().will(invoke(Context));
        MOCKER(genetty_context_return).stubs().will(invoke(ReturnContext));
        MOCKER(genetty_cq_create).stubs().will(invoke(CreateCq));
        MOCKER(genetty_cq_destroy).stubs().will(invoke(DestroyCq));
        MOCKER(genetty_create).stubs().will(invoke(CreateQp));
        MOCKER(genetty_destroy).stubs().will(invoke(DestroyQp));
        MOCKER(genetty_import).stubs().will(invoke(Import));
        MOCKER(genetty_export).stubs().will(invoke(Export));
        MOCKER(genetty_memory_register).stubs().will(invoke(Register));
        MOCKER(genetty_memory_unregister).stubs().will(invoke(Unregister));
        MOCKER(genetty_batch_post).stubs().will(invoke(Post));
        MOCKER(genetty_cq_poll).stubs().will(invoke(Poll));
        MOCKER(genetty_quiesce).stubs().will(invoke(Stop));
        MOCKER(DlOpenDccApi::Load).stubs().will(returnValue(BM_OK));
        DlOpenDccApi::hcc_init = &::hcc_init;
        DlOpenDccApi::hcc_uninit = &::hcc_uninit;
        DlOpenDccApi::hcc_options_init = &::hcc_options_init;
        DlOpenDccApi::hcc_create = &::hcc_create;
        DlOpenDccApi::hcc_destroy = &::hcc_destroy;
        DlOpenDccApi::hcc_memory_register = &::hcc_memory_register;
        DlOpenDccApi::hcc_memory_unregister = &::hcc_memory_unregister;
        DlOpenDccApi::hcc_memory_info_encode = &::hcc_memory_info_encode;
        DlOpenDccApi::hcc_memory_info_decode = &::hcc_memory_info_decode;
        DlOpenDccApi::hcc_memory_free_info = &::hcc_memory_free_info;
        DlOpenDccApi::hcc_tunnel_create = &::hcc_tunnel_create;
        DlOpenDccApi::hcc_tunnel_destroy = &::hcc_tunnel_destroy;
        DlOpenDccApi::hcc_tunnel_export = &::hcc_tunnel_export;
        DlOpenDccApi::hcc_tunnel_import = &::hcc_tunnel_import;
        DlOpenDccApi::hcc_tunnel_free_link_info = &::hcc_tunnel_free_link_info;
        DlOpenDccApi::hcc_tunnel_submit = &::hcc_tunnel_submit;
        DlOpenDccApi::hcc_request_wait = &::hcc_request_wait;
        DlOpenDccApi::hcc_request_release = &::hcc_request_release;
        DlOpenDccApi::hcc_tunnel_quiesce = &::hcc_tunnel_quiesce;
        ASSERT_EQ(hcc_init(GEN_PROT_HOST_RDMA, "kunpeng", 0), HCC_OK);
        hcc_options_t options{};
        hcc_options_init(&options);
        comm = hcc_create(&options);
        ASSERT_NE(comm, nullptr);
        hcc_tunnel_options_t tunnelOptions{128, 0};
        tunnel = hcc_tunnel_create(comm, &tunnelOptions);
        ASSERT_NE(tunnel, nullptr);
        char link[] = "peer";
        hcc_link_info_t info{link, sizeof(link)};
        ASSERT_EQ(hcc_tunnel_import(&tunnel, 0, &info), HCC_OK);
        local.fill(0x19);
        remote.fill(0x73);
        memory = {MT_HOST_DRAM, reinterpret_cast<uint64_t>(local.data()), local.size(), 0, 0};
        ASSERT_EQ(hcc_memory_register(&comm, &memory, 0), HCC_OK);
    }
    void TearDown() override
    {
        stopFailure = false;
        if (request != nullptr) {
            EXPECT_EQ(hcc_tunnel_quiesce(tunnel), HCC_OK);
            EXPECT_EQ(hcc_request_release(&request), HCC_OK);
        }
        EXPECT_EQ(hcc_tunnel_destroy(&tunnel, 0), HCC_OK);
        EXPECT_EQ(hcc_destroy(&comm, 0), HCC_OK);
        hcc_uninit(0);
        GlobalMockObject::verify();
    }
    hcc_copy_desc_t Descriptor(uint64_t offset, uint64_t size)
    {
        return {reinterpret_cast<uint64_t>(local.data()) + offset, reinterpret_cast<uint64_t>(remote.data()) + offset,
                size, memory.lkey, memory.rkey};
    }
    hcc_t comm = nullptr;
    hcc_tunnel_t tunnel = nullptr;
    hcc_request_t request = nullptr;
    hcc_mem_segment_t memory{};
    std::array<uint8_t, 128> local{}, remote{};
};

TEST_F(HccP2pTest, LateRegistrationOffsetWriteReadAndGuards)
{
    auto desc = Descriptor(8, 32);
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, &desc, 1, &request), HCC_OK);
    ASSERT_EQ(hcc_request_wait(request, 100), HCC_OK);
    ASSERT_EQ(hcc_request_release(&request), HCC_OK);
    EXPECT_EQ(remote[7], 0x73);
    EXPECT_EQ(remote[8], 0x19);
    EXPECT_EQ(remote[39], 0x19);
    EXPECT_EQ(remote[40], 0x73);
    remote.fill(0x41);
    desc.local_address += 64;
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_READ, &desc, 1, &request), HCC_OK);
    ASSERT_EQ(hcc_request_wait(request, 100), HCC_OK);
    ASSERT_EQ(hcc_request_release(&request), HCC_OK);
    EXPECT_EQ(local[71], 0x19);
    EXPECT_EQ(local[72], 0x41);
    EXPECT_EQ(local[103], 0x41);
    EXPECT_EQ(local[104], 0x19);
}

TEST_F(HccP2pTest, PartialSubmissionStopsBeforeRelease)
{
    std::array<hcc_copy_desc_t, 2> batch{Descriptor(8, 16), Descriptor(40, 16)};
    failAfter = 1;
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, batch.data(), batch.size(), &request), HCC_OK);
    EXPECT_EQ(hcc_request_wait(request, 100), HCC_POST_FAILED);
    EXPECT_EQ(posted, 2);
    EXPECT_EQ(stopped, 1);
    EXPECT_EQ(remote[8], 0x19);
    EXPECT_EQ(remote[40], 0x73);
    EXPECT_EQ(hcc_request_release(&request), HCC_OK);
    EXPECT_EQ(hcc_memory_unregister(&comm, &memory, 0), HCC_OK);
}

TEST_F(HccP2pTest, PendingRequestPinsMemory)
{
    auto desc = Descriptor(8, 16);
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_READ, &desc, 1, &request), HCC_OK);
    EXPECT_EQ(hcc_memory_unregister(&comm, &memory, 0), HCC_BUSY);
    EXPECT_EQ(hcc_request_release(&request), HCC_BUSY);
    EXPECT_EQ(hcc_tunnel_destroy(&tunnel, 0), HCC_BUSY);
    EXPECT_EQ(hcc_destroy(&comm, 0), HCC_BUSY);
    EXPECT_EQ(hcc_request_wait(request, 100), HCC_OK);
    EXPECT_EQ(hcc_request_release(&request), HCC_OK);
    EXPECT_EQ(hcc_memory_unregister(&comm, &memory, 0), HCC_OK);
}

TEST_F(HccP2pTest, TimeoutQuiescesDma)
{
    auto desc = Descriptor(8, 16);
    stall = true;
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, &desc, 1, &request), HCC_OK);
    EXPECT_EQ(hcc_request_wait(request, 0), HCC_TIMEOUT);
    EXPECT_EQ(stopped, 1);
    EXPECT_EQ(hcc_request_release(&request), HCC_OK);
}

TEST_F(HccP2pTest, StopFailureRetainsRequestAndMemory)
{
    auto desc = Descriptor(8, 16);
    stall = stopFailure = true;
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, &desc, 1, &request), HCC_OK);
    EXPECT_EQ(hcc_request_wait(request, 0), HCC_DEVICE_ERROR);
    EXPECT_EQ(hcc_request_release(&request), HCC_BUSY);
    EXPECT_EQ(hcc_memory_unregister(&comm, &memory, 0), HCC_BUSY);
    stopFailure = false;
    EXPECT_EQ(hcc_tunnel_quiesce(tunnel), HCC_OK);
    EXPECT_EQ(hcc_request_release(&request), HCC_OK);
}

TEST_F(HccP2pTest, BatchRejectsOutOfRangeBeforeDma)
{
    std::array<hcc_copy_desc_t, 2> batch{Descriptor(8, 16), Descriptor(120, 16)};
    EXPECT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, batch.data(), batch.size(), &request), HCC_INVALID_PARAM);
    EXPECT_EQ(request, nullptr);
    EXPECT_EQ(posted, 0);
}

TEST_F(HccP2pTest, MultiplePeersHaveIndependentRequests)
{
    hcc_tunnel_options_t options{128, 0};
    auto second = hcc_tunnel_create(comm, &options);
    char data[] = "peer2";
    hcc_link_info_t info{data, sizeof(data)};
    ASSERT_EQ(hcc_tunnel_import(&second, 0, &info), HCC_OK);
    auto firstDesc = Descriptor(8, 16);
    auto secondDesc = Descriptor(48, 16);
    local[48] = 0x45;
    hcc_request_t secondRequest = nullptr;
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, &firstDesc, 1, &request), HCC_OK);
    ASSERT_EQ(hcc_tunnel_submit(second, OP_WRITE, &secondDesc, 1, &secondRequest), HCC_OK);
    EXPECT_EQ(hcc_request_wait(secondRequest, 100), HCC_OK);
    EXPECT_EQ(hcc_request_wait(request, 100), HCC_OK);
    EXPECT_EQ(remote[8], 0x19);
    EXPECT_EQ(remote[48], 0x45);
    EXPECT_EQ(hcc_request_release(&secondRequest), HCC_OK);
    EXPECT_EQ(hcc_request_release(&request), HCC_OK);
    EXPECT_EQ(hcc_tunnel_destroy(&second, 0), HCC_OK);
}

using namespace ock::mf;
using namespace ock::mf::transport;

TEST(OpenDccSelectionTest, ExplicitEnvironmentSelectsBackend)
{
    const char *value = std::getenv("MF_HYBM_RDMA_USE_OPENDCC");
    bool enabled = value != nullptr && std::strcmp(value, "1") == 0;
    ASSERT_EQ(OpenDccEnabled(), enabled);
    if (!enabled) {
        EXPECT_FALSE(OpenDccHostEnabled());
        return;
    }
    auto open = reinterpret_cast<int32_t (*)(OpenDccTransportManager *, const TransportOptions &)>(
        &OpenDccTransportManager::OpenDevice);
    MOCKER(open).stubs().will(returnValue(BM_OK));
    ComposeTransportManager manager(nullptr);
    TransportOptions options{};
    options.protocol = HYBM_DOP_TYPE_DEVICE_RDMA;
    options.useOpenDcc = true;
    EXPECT_EQ(manager.OpenDevice(options), BM_OK);
    auto selected = manager.GetTransport(HYBM_DOP_TYPE_DEVICE_RDMA);
#ifdef ASCEND_NPU
    EXPECT_NE(dynamic_cast<device::DeviceRdmaOpenDccTransportManager *>(selected.get()), nullptr);
#else
    EXPECT_NE(dynamic_cast<host::HostRdmaOpenDccTransportManager *>(selected.get()), nullptr);
    EXPECT_TRUE(OpenDccHostEnabled());
#endif
    EXPECT_EQ(manager.CloseDevice(), BM_OK);
    GlobalMockObject::verify();
}

TEST_F(HccP2pTest, RepeatedRegistrationKeepsMemoryUntilLastReference)
{
    ASSERT_EQ(hcc_memory_register(&comm, &memory, 0), HCC_OK);
    ASSERT_EQ(hcc_memory_unregister(&comm, &memory, 0), HCC_OK);
    auto desc = Descriptor(8, 16);
    ASSERT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, &desc, 1, &request), HCC_OK);
    EXPECT_EQ(hcc_request_wait(request, 100), HCC_OK);
    EXPECT_EQ(hcc_request_release(&request), HCC_OK);
    EXPECT_EQ(hcc_memory_unregister(&comm, &memory, 0), HCC_OK);
    EXPECT_EQ(hcc_tunnel_submit(tunnel, OP_WRITE, &desc, 1, &request), HCC_INVALID_PARAM);
}

uint16_t FreePort()
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    EXPECT_EQ(bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)), 0);
    socklen_t size = sizeof(address);
    EXPECT_EQ(getsockname(fd, reinterpret_cast<sockaddr *>(&address), &size), 0);
    close(fd);
    return ntohs(address.sin_port);
}

TEST_F(HccP2pTest, MemFabricManagersHandshakeKeysBatchAndReadback)
{
    setenv("MF_OPENDCC_RDMA_IP", "127.0.0.1", 1);
    std::array<host::HostRdmaOpenDccTransportManager, 3> managers;
    std::array<std::array<uint8_t, 128>, 3> buffers{};
    std::array<TransportMemoryKey, 3> keys;
    for (uint32_t rank = 0; rank < managers.size(); ++rank) {
        TransportOptions options{};
        options.rankId = rank;
        options.rankCount = managers.size();
        options.protocol = HYBM_DOP_TYPE_DEVICE_RDMA;
        options.initialType = HYBM_TYPE_HOST_INITIATE;
        auto port = FreePort();
        options.nic = "tcp://127.0.0.1:" + std::to_string(port - rank);
        ASSERT_EQ(managers[rank].OpenDevice(options), BM_OK);
        EXPECT_NE(managers[rank].GetNic().find("tcp://127.0.0.1:"), std::string::npos);
        buffers[rank].fill(0x70 + rank);
        TransportMemoryRegion mr{};
        mr.addr = reinterpret_cast<uint64_t>(buffers[rank].data());
        mr.size = buffers[rank].size();
        mr.flags = REG_MR_FLAG_DRAM;
        ASSERT_EQ(managers[rank].RegisterMemoryRegion(mr), BM_OK);
        ASSERT_EQ(managers[rank].QueryMemoryKey(mr.addr, keys[rank]), BM_OK);
        managers[rank].UpdateMemoryKey(keys[rank], reinterpret_cast<void *>(0x1000000ULL * (rank + 1)));
        EXPECT_TRUE(managers[rank].QueryHasRegistered(mr.addr + 8, 16));
        EXPECT_FALSE(managers[rank].QueryHasRegistered(mr.addr + 120, 16));
    }
    HybmTransPrepareOptions peers;
    for (uint32_t rank = 0; rank < managers.size(); ++rank) {
        TransportRankPrepareInfo info;
        info.nic = managers[rank].GetNic();
        info.privateData = managers[rank].GetPrivateData();
        info.memKeys.push_back(keys[rank]);
        peers.options[rank] = info;
    }
    auto initial = peers;
    initial.options.erase(2);
    for (auto &manager : managers) {
        ASSERT_EQ(manager.Prepare(initial), BM_OK);
    }
    for (uint32_t rank = 1; rank < managers.size(); ++rank) {
        if (rank == 2) {
            auto entityUpdate = peers;
            for (auto &entry : entityUpdate.options) {
                entry.second.memKeys.clear();
            }
            for (auto &manager : managers) {
                ASSERT_EQ(manager.UpdateRankOptions(entityUpdate), BM_OK);
            }
            auto address = reinterpret_cast<uint64_t>(buffers[0].data());
            ASSERT_EQ(managers[0].WriteRemote(1, address + 8, 0x2000010, 16), BM_OK);
            ASSERT_EQ(managers[0].ReadRemote(1, address + 64, 0x2000010, 16), BM_OK);
            for (auto &manager : managers) {
                ASSERT_EQ(manager.UpdateRankOptions(peers), BM_OK);
            }
        }
        int accepted = BM_ERROR;
        std::thread accept([&]() { accepted = managers[rank].ConnectRank(0); });
        auto ret = managers[0].ConnectRank(rank);
        accept.join();
        ASSERT_EQ(ret, BM_OK);
        ASSERT_EQ(accepted, BM_OK);
        EXPECT_EQ(managers[rank].GetConnectedProtocols(0), std::vector<uint32_t>{HYBM_DOP_TYPE_DEVICE_RDMA});
        buffers[0][8] = 0x20 + rank;
        auto local = reinterpret_cast<uint64_t>(buffers[0].data());
        auto remote = 0x1000000ULL * (rank + 1);
        ASSERT_EQ(managers[0].WriteRemote(rank, local + 8, remote + 16, 16), BM_OK);
        EXPECT_EQ(buffers[rank][15], 0x70 + rank);
        EXPECT_EQ(buffers[rank][16], 0x20 + rank);
        EXPECT_EQ(buffers[rank][32], 0x70 + rank);
        buffers[rank][16] = 0x40 + rank;
        ASSERT_EQ(managers[0].ReadRemote(rank, local + 64, remote + 16, 16), BM_OK);
        EXPECT_EQ(buffers[0][64], 0x40 + rank);
        EXPECT_EQ(buffers[0][63], 0x70);
        EXPECT_EQ(buffers[0][80], 0x70);
    }
    auto local = reinterpret_cast<uint64_t>(buffers[0].data());
    CopyDescriptor batch{{reinterpret_cast<void *>(local + 8), reinterpret_cast<void *>(local + 32)},
                         {reinterpret_cast<void *>(0x2000010), reinterpret_cast<void *>(0x2000030)},
                         {16, 16}};
    failAfter = posted + 1;
    auto previousStops = stopped;
    EXPECT_NE(managers[0].WriteRemoteBatchAsync(1, batch), BM_OK);
    EXPECT_GT(stopped, previousStops);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!managers[1].GetConnectedProtocols(0).empty() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
    }
    EXPECT_TRUE(managers[0].GetConnectedProtocols(1).empty());
    EXPECT_TRUE(managers[1].GetConnectedProtocols(0).empty());
    auto previousPosts = posted;
    failAfter = -1;
    int accepted = BM_ERROR;
    std::thread reconnect([&]() { accepted = managers[1].ConnectRank(0); });
    auto connected = managers[0].ConnectRank(1);
    reconnect.join();
    ASSERT_EQ(connected, BM_OK);
    ASSERT_EQ(accepted, BM_OK);
    EXPECT_EQ(posted, previousPosts);
    ASSERT_EQ(managers[0].WriteRemote(1, local + 8, 0x2000010, 16), BM_OK);
    EXPECT_EQ(posted, previousPosts + 1);
    EXPECT_EQ(managers[0].UnregisterMemoryRegion(local), BM_OK);
    for (auto &manager : managers) {
        EXPECT_EQ(manager.CloseDevice(), BM_OK);
    }
}

TEST(OpenDccSelectionTest, PureDeviceRdmaUsesConfiguredBackend)
{
    if (OpenDccEnabled()) {
        MOCKER(DlOpenDccApi::Load).expects(exactly(4)).will(returnValue(BM_OK));
        MOCKER(DlApi::LoadExtendLibrary).expects(never());
    } else {
        MOCKER(DlOpenDccApi::Load).expects(never());
        MOCKER(DlApi::LoadExtendLibrary).expects(exactly(4)).will(returnValue(BM_OK));
    }
    MemEntityDefault entity(102);
    auto &options = entity.options_;
    options.bmType = HYBM_TYPE_HOST_INITIATE;
    options.bmDataOpType = HYBM_DOP_TYPE_DEVICE_RDMA;
    for (auto scene : {HYBM_SCENE_DEFAULT, HYBM_SCENE_TRANS, HYBM_SCENE_OFFLOAD}) {
        options.scene = scene;
        EXPECT_EQ(entity.LoadExtendLibrary(), BM_OK);
    }
    options.scene = HYBM_SCENE_DEFAULT;
    options.bmType = HYBM_TYPE_AI_CORE_INITIATE;
    options.clusterRole = HYBM_CLUSTER_ROLE_PROXY;
    EXPECT_EQ(entity.LoadExtendLibrary(), BM_OK);
    GlobalMockObject::verify();
}

TEST(OpenDccSelectionTest, HostRdmaAndMixedProtocolsLoadOriginalLibraries)
{
    MOCKER(DlOpenDccApi::Load).expects(never());
    MOCKER(DlApi::LoadExtendLibrary).expects(exactly(2)).will(returnValue(BM_OK));
    MemEntityDefault entity(102);
    entity.options_.bmType = HYBM_TYPE_HOST_INITIATE;
    entity.options_.scene = HYBM_SCENE_DEFAULT;
    entity.options_.bmDataOpType = HYBM_DOP_TYPE_HOST_RDMA;
    EXPECT_EQ(entity.LoadExtendLibrary(), BM_OK);
    entity.options_.bmDataOpType = static_cast<hybm_data_op_type>(HYBM_DOP_TYPE_DEVICE_RDMA | HYBM_DOP_TYPE_SDMA);
    EXPECT_EQ(entity.LoadExtendLibrary(), BM_OK);
    GlobalMockObject::verify();
}

TEST(OpenDccSelectionTest, SelectedBackendFailureDoesNotLoadOriginalLibraries)
{
    if (!OpenDccEnabled()) {
        GTEST_SKIP() << "Run with MF_HYBM_RDMA_USE_OPENDCC=1";
    }
    MOCKER(DlOpenDccApi::Load).expects(once()).will(returnValue(BM_ERROR));
    MOCKER(DlApi::LoadExtendLibrary).expects(never());
    MemEntityDefault entity(102);
    entity.options_.bmType = HYBM_TYPE_HOST_INITIATE;
    entity.options_.bmDataOpType = HYBM_DOP_TYPE_DEVICE_RDMA;
    entity.options_.scene = HYBM_SCENE_DEFAULT;
    EXPECT_EQ(entity.LoadExtendLibrary(), BM_ERROR);
    GlobalMockObject::verify();
}

TEST_F(HccP2pTest, PublicUnregisterReleasesSliceAndVaOnMrDeregistrationFailure)
{
    if (!OpenDccHostEnabled()) {
        GTEST_SKIP() << "Run with MF_HYBM_RDMA_USE_OPENDCC=1";
    }
    using namespace ock::smem;
    setenv("MF_OPENDCC_RDMA_IP", "127.0.0.1", 1);
    auto entity = std::static_pointer_cast<MemEntityDefault>(MemEntityFactory::Instance().GetOrCreateEngine(103, 0));
    entity->options_.rankCount = 2;
    entity->options_.bmType = HYBM_TYPE_HOST_INITIATE;
    entity->options_.bmDataOpType = HYBM_DOP_TYPE_DEVICE_RDMA;
    entity->options_.scene = HYBM_SCENE_DEFAULT;
    std::strcpy(entity->options_.transUrl, "tcp://127.0.0.1:21000");
    entity->tagManager_ = std::make_shared<HybmEntityTagInfo>();
    ASSERT_EQ(entity->LoadExtendLibrary(), BM_OK);
    ASSERT_EQ(entity->InitTransManager(), BM_OK);
    entity->initialized_ = true;
    MemSegmentOptions options{};
    options.segType = HYBM_MST_DRAM;
    options.dataOpType = HYBM_DOP_TYPE_DEVICE_RDMA;
    auto segment = std::make_shared<HybmConnBasedSegment>(options, 103);
    entity->dramSegment_ = segment;
    auto address = reinterpret_cast<uint64_t>(local.data());
    auto slice = std::make_shared<MemSlice>(0, HYBM_MEM_TYPE_HOST, MEM_PT_TYPE_SVM, 0, address, local.size());
    segment->slices_.emplace(0, MemSliceStatus(slice));
    BaseAllocatedGvaInfo va{};
    va.va[HVM_HVA] = address;
    va.size = local.size();
    va.memType = HYBM_MEM_TYPE_HOST;
    ASSERT_EQ(HybmVaManager::GetInstance().AddVaInfo(va), BM_OK);
    TransportMemoryRegion mr{};
    mr.addr = address;
    mr.size = local.size();
    mr.flags = REG_MR_FLAG_DRAM;
    ASSERT_EQ(entity->transportManager_->RegisterMemoryRegion(mr), BM_OK);
    SmemBmEntryOptions entryOptions{103, 0, 2, 1000};
    SmemBmEntryPtr entry = new SmemBmEntry(entryOptions, StorePtr{});
    entry->entity_ = entity.get();
    entry->inited_ = true;
    entry->registedSlice_[address] = {local.size(), slice->ConvertToId()};
    auto handle = reinterpret_cast<smem_bm_t>(entry.Get());
    auto &entries = SmemBmEntryManager::Instance();
    auto wasInitialized = entries.inited_;
    auto wasBmInitialized = g_smemBmInited;
    g_smemBmInited = true;
    entries.inited_ = true;
    entries.ptr2EntryMap_[reinterpret_cast<uintptr_t>(handle)] = entry;
    deregisterFailures = 1;
    EXPECT_EQ(smem_bm_unregister_user_mem(handle, address), SM_OK);
    EXPECT_TRUE(entry->registedSlice_.empty());
    EXPECT_TRUE(segment->slices_.empty());
    EXPECT_TRUE(entity->transportManager_->QueryHasRegistered(address, local.size()));
    EXPECT_FALSE(HybmVaManager::GetInstance().FindAllocByVa(address, HVM_HVA).second);
    entries.ptr2EntryMap_.erase(reinterpret_cast<uintptr_t>(handle));
    entries.inited_ = wasInitialized;
    g_smemBmInited = wasBmInitialized;
    entry->inited_ = false;
    entry->entity_ = nullptr;
    EXPECT_EQ(entity->transportManager_->CloseDevice(), BM_OK);
    entity->initialized_ = false;
    MemEntityFactory::Instance().RemoveEngine(entity.get());
}

TEST_F(HccP2pTest, TwoEntityIdsShareBasePortAndKeepIndependentConnections)
{
    if (!OpenDccHostEnabled()) {
        GTEST_SKIP() << "Run with MF_HYBM_RDMA_USE_OPENDCC=1";
    }
    setenv("MF_OPENDCC_RDMA_IP", "127.0.0.1", 1);
    std::array<std::shared_ptr<MemEntityDefault>, 4> entities;
    std::array<TransManagerPtr, 4> managers;
    std::array<std::array<uint8_t, 32>, 4> buffers{};
    for (uint32_t i = 0; i < entities.size(); ++i) {
        entities[i] = std::make_shared<MemEntityDefault>(110 + i / 2);
        auto &options = entities[i]->options_;
        options.rankId = i % 2;
        options.rankCount = 2;
        options.bmType = HYBM_TYPE_HOST_INITIATE;
        options.bmDataOpType = HYBM_DOP_TYPE_DEVICE_RDMA;
        options.scene = HYBM_SCENE_DEFAULT;
        std::strcpy(options.transUrl, "tcp://127.0.0.1:21000");
        entities[i]->tagManager_ = std::make_shared<HybmEntityTagInfo>();
        ASSERT_EQ(entities[i]->LoadExtendLibrary(), BM_OK);
        ASSERT_EQ(entities[i]->InitTransManager(), BM_OK);
        auto compose = std::dynamic_pointer_cast<ComposeTransportManager>(entities[i]->transportManager_);
        managers[i] = compose->GetTransport(HYBM_DOP_TYPE_DEVICE_RDMA);
        TransportMemoryRegion mr{};
        mr.addr = reinterpret_cast<uint64_t>(buffers[i].data());
        mr.size = buffers[i].size();
        mr.flags = REG_MR_FLAG_DRAM;
        ASSERT_EQ(managers[i]->RegisterMemoryRegion(mr), BM_OK);
    }
    EXPECT_NE(managers[0]->GetNic(), managers[2]->GetNic());
    EXPECT_NE(managers[1]->GetNic(), managers[3]->GetNic());
    for (uint32_t group = 0; group < 2; ++group) {
        auto index = group * 2;
        HybmTransPrepareOptions prepare;
        for (uint32_t rank = 0; rank < 2; ++rank) {
            auto &info = prepare.options[rank];
            auto &manager = managers[index + rank];
            info.nic = manager->GetNic();
            info.privateData = manager->GetPrivateData();
            TransportMemoryKey key;
            ASSERT_EQ(manager->QueryMemoryKey(reinterpret_cast<uint64_t>(buffers[index + rank].data()), key), BM_OK);
            info.memKeys.push_back(key);
        }
        ASSERT_EQ(managers[index]->Prepare(prepare), BM_OK);
        ASSERT_EQ(managers[index + 1]->Prepare(prepare), BM_OK);
        int accepted = BM_ERROR;
        std::thread accept([&]() { accepted = managers[index + 1]->ConnectRank(0); });
        auto result = managers[index]->ConnectRank(1);
        accept.join();
        ASSERT_EQ(result, BM_OK);
        ASSERT_EQ(accepted, BM_OK);
        buffers[index][0] = 0x40 + group;
        ASSERT_EQ(managers[index]->WriteRemote(1, reinterpret_cast<uint64_t>(buffers[index].data()),
                                               reinterpret_cast<uint64_t>(buffers[index + 1].data()), 32),
                  BM_OK);
        EXPECT_EQ(buffers[index + 1][0], 0x40 + group);
    }
    EXPECT_EQ(managers[0]->CloseDevice(), BM_OK);
    EXPECT_EQ(managers[1]->CloseDevice(), BM_OK);
    buffers[2][0] = 0x62;
    ASSERT_EQ(managers[2]->WriteRemote(1, reinterpret_cast<uint64_t>(buffers[2].data()),
                                       reinterpret_cast<uint64_t>(buffers[3].data()), 32),
              BM_OK);
    EXPECT_EQ(buffers[3][0], 0x62);
    auto &factory = MemEntityFactory::Instance();
    factory.engines_[111] = entities[2];
    factory.enginesFromAddress_[entities[2].get()] = 111;
    ock::smem::SmemBmEntryOptions entryOptions{111, 0, 2, 1000};
    ock::smem::SmemBmEntry entry(entryOptions, ock::smem::StorePtr{});
    entry.entity_ = entities[2].get();
    auto states = entry.OnQueryLinkState();
    ASSERT_EQ(states.size(), 1U);
    EXPECT_EQ(states[0].state, 4);
    failAfter = posted;
    EXPECT_NE(managers[2]->WriteRemote(1, reinterpret_cast<uint64_t>(buffers[2].data()),
                                       reinterpret_cast<uint64_t>(buffers[3].data()), 32),
              BM_OK);
    EXPECT_TRUE(managers[2]->GetConnectedProtocols(1).empty());
    states = entry.OnQueryLinkState();
    ASSERT_EQ(states.size(), 1U);
    EXPECT_EQ(states[0].state, 4);
    entry.entity_ = nullptr;
    factory.enginesFromAddress_.erase(entities[2].get());
    factory.engines_.erase(111);
    for (auto &manager : managers) {
        EXPECT_EQ(manager->CloseDevice(), BM_OK);
    }
}

TEST(OpenDccSelectionTest, SkipHostToHostKeepsDeviceConnections)
{
    host::HostRdmaOpenDccTransportManager hostManager;
    device::DeviceRdmaOpenDccTransportManager deviceManager;
    hostManager.context_.provider = HOST_RDMA_GENETTY;
    deviceManager.context_.provider = DEVICE_RDMA_GENETTY;
    hostManager.options_.rankCount = 3;
    deviceManager.options_.rankCount = 3;
    HybmTransPrepareOptions prepare;
    prepare.options[1].privateData = hostManager.GetPrivateData();
    prepare.options[2].privateData = deviceManager.GetPrivateData();
    ASSERT_EQ(hostManager.Prepare(prepare), BM_OK);
    ASSERT_EQ(deviceManager.Prepare(prepare), BM_OK);
    EXPECT_FALSE(hostManager.IsMetadataOnlyPeer(1));

    hostManager.skipHostToHost_ = true;
    deviceManager.skipHostToHost_ = true;
    EXPECT_TRUE(hostManager.IsMetadataOnlyPeer(1));
    EXPECT_FALSE(hostManager.IsMetadataOnlyPeer(2));
    EXPECT_FALSE(deviceManager.IsMetadataOnlyPeer(1));
    EXPECT_FALSE(deviceManager.IsMetadataOnlyPeer(2));
}

#if defined(NO_XPU)
TEST_F(HccP2pTest, SkipHostToHostKeepsHostPeerOffTheDataPlane)
{
    auto tags = std::make_shared<HybmEntityTagInfo>();
    hybm_options entityOptions{};
    entityOptions.bmDataOpType = HYBM_DOP_TYPE_DEVICE_RDMA;
    ASSERT_EQ(tags->TagInfoInit(entityOptions), BM_OK);
    ComposeTransportManager manager(tags);
    TransportOptions options{};
    options.rankCount = 3;
    options.initialType = HYBM_TYPE_HOST_INITIATE;
    options.protocol = HYBM_DOP_TYPE_DEVICE_RDMA;
    options.useOpenDcc = true;
    options.nic = "tcp://127.0.0.1:21000";
    setenv("MF_OPENDCC_RDMA_IP", "127.0.0.1", 1);
    setenv("MF_OPENDCC_SKIP_HOST_TO_HOST", "1", 1);
    const auto opened = manager.OpenDevice(options);
    unsetenv("MF_OPENDCC_SKIP_HOST_TO_HOST");
    ASSERT_EQ(opened, BM_OK);

    HybmTransPrepareOptions prepare;
    auto &peer = prepare.options[1];
    peer.nic = "device#" + manager.GetTransport(HYBM_DOP_TYPE_DEVICE_RDMA)->GetNic() + ";";
    peer.privateData = manager.GetPrivateData();
    ASSERT_EQ(manager.Prepare(prepare), BM_OK);
    EXPECT_EQ(manager.ConnectRank(1), BM_OK);
    EXPECT_TRUE(manager.GetConnectedProtocols(1).empty());
    EXPECT_NE(manager.ConnectRank(2), BM_OK);
    EXPECT_EQ(manager.CloseDevice(), BM_OK);
}
#endif
} // namespace
