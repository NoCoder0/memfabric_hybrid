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
#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>
#include <vector>

#define private public
#include "smem_tcp_config_store.h"
#undef private
#include "acc_tcp_server_default.h"
#include "acc_tcp_link_complex_default.h"
#include "smem_etcd_store_backend.h"

using namespace ock::smem;
using namespace ock::acc;

namespace ock {
namespace smem {
extern thread_local bool tl_noWaitReconnect;
}
} // namespace ock

namespace {
class ReconnectServer : public AccTcpServerDefault {
public:
    std::atomic<int> calls{0};
    std::function<int(AccTcpLinkComplexPtr &)> connect;
    int ConnectToPeerServer(const std::string &, uint16_t, const AccConnReq &, uint32_t,
                            AccTcpLinkComplexPtr &link) override
    {
        ++calls;
        return connect(link);
    }
};

class RetryLink : public AccTcpLinkComplexDefault {
public:
    RetryLink() : AccTcpLinkComplexDefault(-1, "retry", 2, nullptr)
    {
        established_ = 1;
    }
    int sends{0};
    int NonBlockSend(int16_t, uint32_t, const AccDataBufferPtr &, const AccDataBufferPtr &) override
    {
        ++sends;
        return ACC_OK;
    }
};

class ClosingLink : public RetryLink {
public:
    int closes{0};
    void Close() override
    {
        ++closes;
    }
};

TEST(TcpReconnectCasTest, DirectAndAutomaticReconnectShareGuardAndNotifyBeforeConnect)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    auto oldLink = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr);
    store.accClientLink_ = oldLink.Get();
    int notifications = 0;
    auto observer = std::make_shared<ConfigStoreClientBrokenHandler>([&] {
        ++notifications;
        return SM_OK;
    });
    store.RegisterClientBrokenObserver(observer);

    std::promise<void> entered;
    std::promise<void> release;
    auto released = release.get_future().share();
    server->connect = [&](AccTcpLinkComplexPtr &) {
        if (server->calls.load() == 1) {
            EXPECT_EQ(notifications, 1);
            EXPECT_TRUE(store.reconnecting_.load());
            entered.set_value();
            released.wait();
        }
        return ACC_ERROR;
    };
    auto first = std::async(std::launch::async, [&] { return store.ReConnectAfterBroken(1); });
    auto status = entered.get_future().wait_for(std::chrono::seconds(5));
    if (status != std::future_status::ready) {
        release.set_value();
        FAIL() << "reconnect did not reach ConnectToPeerServer";
    }
    EXPECT_EQ(store.ReConnectAfterBroken(1), SM_NOT_CONNECTED);
    auto data = AccDataBuffer::Create(1U);
    EXPECT_EQ(store.LocalNonBlockSend(0, 0, data, nullptr), ACC_LINK_ERROR);
    store.TryReconnectByHeartbeat();
    EXPECT_EQ(server->calls.load(), 1);
    EXPECT_EQ(notifications, 1);
    EXPECT_TRUE(store.reconnecting_.load());
    release.set_value();
    EXPECT_EQ(first.get(), ACC_ERROR);
    EXPECT_FALSE(store.reconnecting_.load());
    store.NotifyClientBrokenObservers(oldLink.Get(), true);
    EXPECT_EQ(notifications, 1);
}

TEST(TcpReconnectCasTest, FailureAndSuccessReleaseGuardAndKeepObserverDeduplicated)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    auto oldLink = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr);
    store.accClientLink_ = oldLink.Get();
    int notifications = 0;
    auto observer = std::make_shared<ConfigStoreClientBrokenHandler>([&] {
        ++notifications;
        return SM_OK;
    });
    store.RegisterClientBrokenObserver(observer);
    auto link = AccMakeRef<RetryLink>();
    int reconnectCallbacks = 0;
    store.RegisterReconnectHandler([&] {
        EXPECT_TRUE(store.reconnecting_.load());
        EXPECT_EQ(store.accClientLink_.Get(), link.Get());
        ++reconnectCallbacks;
        return SM_OK;
    });
    server->connect = [&](AccTcpLinkComplexPtr &output) {
        EXPECT_TRUE(store.reconnecting_.load());
        EXPECT_EQ(notifications, 1);
        if (server->calls.load() == 1) {
            return ACC_ERROR;
        }
        output = link.Get();
        return ACC_OK;
    };
    EXPECT_EQ(store.ReConnectAfterBroken(1), ACC_ERROR);
    EXPECT_FALSE(store.reconnecting_.load());
    EXPECT_EQ(store.ReConnectAfterBroken(1), ACC_OK);
    EXPECT_FALSE(store.reconnecting_.load());
    EXPECT_TRUE(store.GetConnectStatus());
    EXPECT_EQ(store.ReConnectAfterBroken(1), ACC_OK);
    EXPECT_FALSE(store.reconnecting_.load());
    EXPECT_EQ(server->calls.load(), 3);
    EXPECT_EQ(reconnectCallbacks, 2);
    store.NotifyClientBrokenObservers(oldLink.Get(), true);
    EXPECT_EQ(notifications, 1);
}

TEST(TcpReconnectCasTest, SendFailureRetainsOriginalRetryForLocalAndDistributedBackends)
{
    for (bool distributed : {false, true}) {
        StoreBackendPtr backend = distributed ? SmMakeRef<SmemEtcdStoreBackend>().Get() : nullptr;
        TcpConfigStore store(backend, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
        auto server = AccMakeRef<ReconnectServer>();
        store.accClient_ = server.Get();
        store.accClientLink_ = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr).Get();
        auto link = AccMakeRef<RetryLink>();
        server->connect = [&](AccTcpLinkComplexPtr &output) {
            output = link.Get();
            return ACC_OK;
        };
        auto data = AccDataBuffer::Create(1U);
        EXPECT_EQ(store.LocalNonBlockSend(0, 0, data, nullptr), ACC_OK) << distributed;
        EXPECT_EQ(server->calls.load(), 1);
        EXPECT_EQ(link->sends, 1);
        EXPECT_FALSE(store.reconnecting_.load());
    }
}

/* UT-110-01：发送失败触发同步重连期间，发送线程不得持有全局锁，
   其他线程访问 server 信息必须立即可得 */
TEST(TcpReconnectCasTest, SendReleasesGlobalLockWhileReconnectBlocks)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    store.accClientLink_ = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr).Get();

    std::promise<void> entered;
    std::promise<void> release;
    auto released = release.get_future().share();
    server->connect = [&](AccTcpLinkComplexPtr &) {
        entered.set_value();
        released.wait();
        return ACC_ERROR;
    };

    auto sender = std::async(std::launch::async, [&] {
        auto data = AccDataBuffer::Create(1U);
        return store.LocalNonBlockSend(0, 0, data, nullptr);
    });
    ASSERT_EQ(std::future_status::ready, entered.get_future().wait_for(std::chrono::seconds(5)))
        << "send did not enter ConnectToPeerServer";

    auto begin = std::chrono::steady_clock::now();
    store.SetServerInfo("127.0.0.2", 19001);
    auto elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
    EXPECT_LT(elapsedMs, 1000) << "global lock held during reconnect, elapsedMs: " << elapsedMs;
    EXPECT_EQ(store.serverIp_, "127.0.0.2");

    release.set_value();
    EXPECT_EQ(sender.get(), ACC_LINK_ERROR);
    EXPECT_FALSE(store.reconnecting_.load());
}

/* UT-110-05：重连期间地址被改，旧代次结果不得发布，新链路必须被关闭 */
TEST(TcpReconnectCasTest, StaleReconnectResultDiscardedWhenServerInfoChanged)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    auto broken = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr);
    store.accClientLink_ = broken.Get();

    auto fresh = AccMakeRef<ClosingLink>();
    std::promise<void> entered;
    std::promise<void> release;
    auto released = release.get_future().share();
    server->connect = [&](AccTcpLinkComplexPtr &output) {
        entered.set_value();
        released.wait();
        output = fresh.Get();
        return ACC_OK;
    };

    auto sender = std::async(std::launch::async, [&] {
        auto data = AccDataBuffer::Create(1U);
        return store.LocalNonBlockSend(0, 0, data, nullptr);
    });
    ASSERT_EQ(std::future_status::ready, entered.get_future().wait_for(std::chrono::seconds(5)));

    store.SetServerInfo("127.0.0.2", 19001);
    release.set_value();

    /* 旧结果被丢弃，后续重试仍打在旧断链上 */
    EXPECT_EQ(sender.get(), ACC_LINK_ERROR);
    EXPECT_EQ(fresh->closes, 1);
    EXPECT_NE(store.accClientLink_.Get(), fresh.Get());
    EXPECT_FALSE(store.GetConnectStatus());
    EXPECT_FALSE(store.reconnecting_.load());
}

/* UT-110-02：重连进行中，其余发送失败只返回错误，不得再触发新的 ConnectToPeerServer */
TEST(TcpReconnectCasTest, ConcurrentSendFailuresShareSingleReconnect)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    store.accClientLink_ = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr).Get();

    std::promise<void> entered;
    std::promise<void> release;
    auto released = release.get_future().share();
    server->connect = [&](AccTcpLinkComplexPtr &) {
        entered.set_value();
        released.wait();
        return ACC_ERROR;
    };

    auto data = AccDataBuffer::Create(1U);
    auto first = std::async(std::launch::async, [&] { return store.LocalNonBlockSend(0, 0, data, nullptr); });
    ASSERT_EQ(std::future_status::ready, entered.get_future().wait_for(std::chrono::seconds(5)));

    constexpr int SENDERS = 8;
    std::atomic<int> done{0};
    std::atomic<int> succeeded{0};
    std::vector<std::thread> others;
    for (int i = 0; i < SENDERS; ++i) {
        others.emplace_back([&] {
            if (store.LocalNonBlockSend(0, 0, data, nullptr) == ACC_OK) {
                ++succeeded;
            }
            ++done;
        });
    }
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (done.load() < SENDERS && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    release.set_value();
    EXPECT_EQ(first.get(), ACC_LINK_ERROR);
    for (auto &t : others) {
        t.join();
    }
    EXPECT_EQ(done.load(), SENDERS);
    EXPECT_EQ(succeeded.load(), 0);
    EXPECT_EQ(server->calls.load(), 1);
    EXPECT_FALSE(store.reconnecting_.load());
}

/* 死锁回归（ABBA 环）：observer 在 brokenObserverNotifyMutex_ 内回发（取 mutex_），
   与另一线程的重连（ConnectToPeerServer 阻塞）并发时不得成环。
   修复前 LocalNonBlockSend 持 mutex_ 进重连：T1 持 mutex_ 等 brokenObserverNotifyMutex_，
   T2 持 brokenObserverNotifyMutex_ 的 observer 内回发等 mutex_，本用例将超时失败。 */
TEST(TcpReconnectCasTest, NoDeadlockWhenObserverSendsDuringReconnect)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    store.accClientLink_ = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr).Get();

    std::atomic<int> observerSends{0};
    auto observer = std::make_shared<ConfigStoreClientBrokenHandler>([&] {
        auto data = AccDataBuffer::Create(1U);
        (void)store.LocalNonBlockSend(0, 0, data, nullptr);
        ++observerSends;
        return SM_OK;
    });
    store.RegisterClientBrokenObserver(observer);

    std::promise<void> entered;
    std::promise<void> release;
    auto released = release.get_future().share();
    server->connect = [&](AccTcpLinkComplexPtr &) {
        entered.set_value();
        released.wait();
        return ACC_ERROR;
    };

    // T1：发送失败触发重连，Connect 阻塞在锁外
    auto sender = std::async(std::launch::async, [&] {
        auto data = AccDataBuffer::Create(1U);
        return store.LocalNonBlockSend(0, 0, data, nullptr);
    });
    ASSERT_EQ(std::future_status::ready, entered.get_future().wait_for(std::chrono::seconds(5)))
        << "send did not enter ConnectToPeerServer";

    // T2：断链侧通知，observer 内回发
    auto link2 = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken2", 3, nullptr);
    auto notifier = std::async(std::launch::async, [&] {
        tl_noWaitReconnect = true;
        store.NotifyClientBrokenObservers(link2.Get(), true);
    });
    EXPECT_EQ(std::future_status::ready, notifier.wait_for(std::chrono::seconds(5)))
        << "deadlock: observer send blocked behind reconnect while holding notify lock";

    release.set_value();
    EXPECT_EQ(sender.get(), ACC_LINK_ERROR);
    EXPECT_GE(observerSends.load(), 1);
    EXPECT_FALSE(store.reconnecting_.load());
}

// 并发压力：重连阻塞期间，多发送线程等待重连，断链通知不被阻塞；ConnectToPeerServer 只执行一次（CAS 去重）
TEST(TcpReconnectCasTest, ConcurrentSendersAndNotifierDuringReconnectFinishInTime)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    store.accClientLink_ = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr).Get();

    auto observer = std::make_shared<ConfigStoreClientBrokenHandler>([&] {
        auto data = AccDataBuffer::Create(1U);
        (void)store.LocalNonBlockSend(0, 0, data, nullptr);
        return SM_OK;
    });
    store.RegisterClientBrokenObserver(observer);

    std::promise<void> entered;
    std::promise<void> release;
    auto released = release.get_future().share();
    server->connect = [&](AccTcpLinkComplexPtr &) {
        entered.set_value();
        released.wait();
        return ACC_ERROR;
    };

    auto data = AccDataBuffer::Create(1U);
    auto first = std::async(std::launch::async, [&] { return store.LocalNonBlockSend(0, 0, data, nullptr); });
    ASSERT_EQ(std::future_status::ready, entered.get_future().wait_for(std::chrono::seconds(5)));

    constexpr int SENDERS = 8;
    std::atomic<int> done{0};
    std::vector<std::thread> senders;
    for (int i = 0; i < SENDERS; ++i) {
        senders.emplace_back([&] {
            (void)store.LocalNonBlockSend(0, 0, data, nullptr);
            ++done;
        });
    }
    auto link2 = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken2", 3, nullptr);
    auto notifier = std::async(std::launch::async, [&] {
        tl_noWaitReconnect = true;
        store.NotifyClientBrokenObservers(link2.Get(), true);
    });

    EXPECT_EQ(std::future_status::ready, notifier.wait_for(std::chrono::seconds(5)))
        << "deadlock: notifier blocked during reconnect";
    // 发送者等待重连结束，重连未完成前不返回
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    EXPECT_EQ(done.load(), 0);
    release.set_value();
    EXPECT_EQ(first.get(), ACC_LINK_ERROR);
    for (auto &t : senders) {
        t.join();
    }
    EXPECT_EQ(server->calls.load(), 1);
    EXPECT_FALSE(store.reconnecting_.load());
}

// ===== 阻塞发送等待重连 =====
// 公共场景：重连线程卡在 ConnectToPeerServer，reconnecting_ 为 true，直到 Release()
struct StuckReconnect {
    TcpConfigStore store{nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0};
    decltype(AccMakeRef<ReconnectServer>()) server = AccMakeRef<ReconnectServer>();
    AccTcpLinkComplexPtr newLink;
    int connectResult = ACC_ERROR;
    std::shared_ptr<std::promise<void>> entered = std::make_shared<std::promise<void>>();
    std::once_flag enteredOnce_;
    std::shared_ptr<std::promise<void>> release = std::make_shared<std::promise<void>>();
    std::shared_future<void> released = release->get_future().share();
    std::future<Result> reconnect;
    bool releasedOnce = false;

    StuckReconnect()
    {
        store.accClient_ = server.Get();
        store.accClientLink_ = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr).Get();
        server->connect = [this](AccTcpLinkComplexPtr &link) {
            // 用例可能触发第二次重连，entered 只需通知一次
            std::call_once(enteredOnce_, [&] { entered->set_value(); });
            released.wait();
            link = newLink;
            return connectResult;
        };
        reconnect = std::async(std::launch::async, [this] { return store.ReConnectAfterBroken(1); });
    }
    ~StuckReconnect()
    {
        Release();
        // 用例若已 get()，future 不再关联状态，不能再次 wait
        if (reconnect.valid()) {
            reconnect.wait();
        }
    }
    bool WaitEntered()
    {
        return entered->get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready;
    }
    void Release()
    {
        if (!releasedOnce) {
            releasedOnce = true;
            release->set_value();
        }
    }
};

static int64_t ElapsedMsSince(const std::chrono::steady_clock::time_point &start)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
}

// 重连进行期间：阻塞发送等待重连结束后在新链路重发；等待期间不持有 mutex_
TEST(TcpReconnectCasTest, BlockedSendWaitsForOngoingReconnectThenResendsOnNewLink)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto newLink = AccMakeRef<RetryLink>();
    s.newLink = newLink.Get();
    s.connectResult = ACC_OK;

    auto blocked =
        std::async(std::launch::async, [&] { return s.store.SendMessageBlocked(std::vector<uint8_t>{1}, 2); });
    EXPECT_EQ(std::future_status::timeout, blocked.wait_for(std::chrono::milliseconds(300)));
    // 等待者不持 mutex_：其他线程能立即拿到锁
    auto locked = std::async(std::launch::async, [&] { std::lock_guard<std::recursive_mutex> guard(s.store.mutex_); });
    EXPECT_EQ(std::future_status::ready, locked.wait_for(std::chrono::milliseconds(300)));

    s.Release();
    EXPECT_EQ(s.reconnect.get(), SM_OK);
    EXPECT_EQ(std::future_status::ready, blocked.wait_for(std::chrono::seconds(5)));
    EXPECT_EQ(newLink->sends, 1);
    EXPECT_FALSE(s.store.reconnecting_.load());
}

// 重连始终不结束：等待到 RECONNECT_WAIT_MS 上限后按发送失败返回，reconnecting_ 仍为 true
TEST(TcpReconnectCasTest, BlockedSendGivesUpAfterBoundedWaitWhenReconnectNeverFinishes)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto start = std::chrono::steady_clock::now();
    auto blocked =
        std::async(std::launch::async, [&] { return s.store.SendMessageBlocked(std::vector<uint8_t>{1}, 6); });
    EXPECT_EQ(std::future_status::ready, blocked.wait_for(std::chrono::seconds(8)));
    auto elapsed = std::chrono::steady_clock::now() - start;
    EXPECT_EQ(blocked.get(), nullptr);
    EXPECT_GE(elapsed, std::chrono::seconds(4));
    EXPECT_LT(elapsed, std::chrono::seconds(8));
    EXPECT_TRUE(s.store.reconnecting_.load());
    s.Release();
    EXPECT_EQ(s.reconnect.get(), ACC_ERROR);
}

// waitTimeoutSec 为 0 同样等待重连
TEST(TcpReconnectCasTest, BlockedSendWithZeroTimeoutWaitsForReconnectUpToCap)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(s.store.SendMessageBlocked(std::vector<uint8_t>{1}, 0), nullptr);
    auto elapsed = ElapsedMsSince(start);
    EXPECT_GE(elapsed, 4500);
    EXPECT_LT(elapsed, 8000);
}

// 重连未完成时，阻塞发送最多等待 RECONNECT_WAIT_MS 后返回错误
TEST(TcpReconnectCasTest, BlockedSendWaitsForReconnectUpToCap)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(s.store.SendMessageBlocked(std::vector<uint8_t>{1}, 1), nullptr);
    auto elapsed = ElapsedMsSince(start);
    EXPECT_GE(elapsed, 4500);
    EXPECT_LT(elapsed, 8000);
}

// 非阻塞发送路径同样等待重连
TEST(TcpReconnectCasTest, NonBlockSendWaitsForReconnectUpToCap)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto start = std::chrono::steady_clock::now();
    EXPECT_EQ(s.store.SendMessageNonBlock(std::vector<uint8_t>{1}), ACC_LINK_ERROR);
    auto elapsed = ElapsedMsSince(start);
    EXPECT_GE(elapsed, 4500);
    EXPECT_LT(elapsed, 8000);
}

// 链路可用时不等待，即使 reconnecting_ 为 true（例如旧快照触发的多余重连）
TEST(TcpReconnectCasTest, HealthyLinkSendsWithoutWaitingEvenIfReconnecting)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto link = AccMakeRef<RetryLink>();
    store.accClientLink_ = link.Get();
    store.reconnecting_ = true;
    auto start = std::chrono::steady_clock::now();
    auto blocked = std::async(std::launch::async, [&] { return store.SendMessageBlocked(std::vector<uint8_t>{1}, 1); });
    EXPECT_EQ(std::future_status::ready, blocked.wait_for(std::chrono::seconds(4)));
    EXPECT_LT(ElapsedMsSince(start), 3000);
    EXPECT_EQ(link->sends, 1);
    store.reconnecting_ = false;
}

// 多个等待者：不会发起多余重连，重连结束后全部在新链路重发
TEST(TcpReconnectCasTest, ConcurrentBlockedSendersAllResendOnNewLinkAfterSingleReconnect)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto newLink = AccMakeRef<RetryLink>();
    s.newLink = newLink.Get();
    s.connectResult = ACC_OK;
    constexpr int kSenders = 8;
    std::vector<std::future<std::shared_ptr<ock::acc::AccTcpRequestContext>>> waiters;
    for (int i = 0; i < kSenders; ++i) {
        waiters.push_back(
            std::async(std::launch::async, [&] { return s.store.SendMessageBlocked(std::vector<uint8_t>{1}, 2); }));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(s.server->calls.load(), 1);
    s.Release();
    EXPECT_EQ(s.reconnect.get(), SM_OK);
    for (auto &waiter : waiters) {
        EXPECT_EQ(std::future_status::ready, waiter.wait_for(std::chrono::seconds(6)));
    }
    EXPECT_EQ(newLink->sends, kSenders);
    EXPECT_EQ(s.server->calls.load(), 1);
}

// 重连失败：等待者重发仍失败并返回错误；之后下一次阻塞发送能再次发起重连
TEST(TcpReconnectCasTest, BlockedSendReturnsErrorAfterFailedReconnectAndNextCallRetries)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto blocked =
        std::async(std::launch::async, [&] { return s.store.SendMessageBlocked(std::vector<uint8_t>{1}, 6); });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    s.Release();
    EXPECT_EQ(std::future_status::ready, blocked.wait_for(std::chrono::seconds(6)));
    EXPECT_EQ(blocked.get(), nullptr);
    EXPECT_EQ(s.reconnect.get(), ACC_ERROR);
    EXPECT_FALSE(s.store.reconnecting_.load());
    // 对方重连失败：等待者只重发一次，不再次发起重连
    EXPECT_EQ(s.server->calls.load(), 1);
    // 第二次调用重新发起重连，在新链路重发
    auto newLink = AccMakeRef<RetryLink>();
    s.newLink = newLink.Get();
    s.connectResult = ACC_OK;
    auto second =
        std::async(std::launch::async, [&] { return s.store.SendMessageBlocked(std::vector<uint8_t>{1}, 1); });
    EXPECT_EQ(std::future_status::ready, second.wait_for(std::chrono::seconds(6)));
    EXPECT_EQ(s.server->calls.load(), 2);
    EXPECT_EQ(newLink->sends, 1);
}

// 重连回调内切换 server：链路发布后不得再把连接状态覆盖为已连接
TEST(TcpReconnectCasTest, ReconnectHandlerSwitchingServerLeavesStatusDisconnected)
{
    StuckReconnect s;
    ASSERT_TRUE(s.WaitEntered());
    auto newLink = AccMakeRef<RetryLink>();
    s.newLink = newLink.Get();
    s.connectResult = ACC_OK;
    std::atomic<bool> handlerCalled{false};
    s.store.RegisterReconnectHandler([&] {
        handlerCalled = true;
        (void)s.store.SetServerInfo("127.0.0.1", 19001);
        return 0;
    });

    s.Release();
    EXPECT_EQ(s.reconnect.get(), SM_OK);
    EXPECT_TRUE(handlerCalled.load());
    EXPECT_FALSE(s.store.GetConnectStatus());
    EXPECT_EQ(s.store.accClientLink_, nullptr);
}

// observer 内发送失败触发重连，重入 NotifyClientBrokenObservers：不得对非递归锁二次加锁
TEST(TcpReconnectCasTest, BrokenObserverTriggeringReconnectDoesNotDeadlock)
{
    TcpConfigStore store(nullptr, "127.0.0.1", 19000, ConfigStoreModel::CSM_CLIENT, true, 2, 0);
    auto server = AccMakeRef<ReconnectServer>();
    store.accClient_ = server.Get();
    auto brokenLink = AccMakeRef<AccTcpLinkComplexDefault>(-1, "broken", 1, nullptr);
    store.accClientLink_ = brokenLink.Get();
    server->connect = [](AccTcpLinkComplexPtr &) { return ACC_ERROR; };
    std::atomic<int> observerCalls{0};
    auto observer = std::make_shared<ConfigStoreClientBrokenHandler>([&] {
        observerCalls++;
        (void)store.SendMessageBlocked(std::vector<uint8_t>{1}, 1);
        return 0;
    });
    store.RegisterClientBrokenObserver(observer);

    auto done = std::make_shared<std::promise<void>>();
    auto finished = done->get_future();
    std::thread([&store, brokenLink, done] {
        (void)store.LinkBrokenHandler(brokenLink.Get());
        done->set_value();
    }).detach();
    EXPECT_EQ(std::future_status::ready, finished.wait_for(std::chrono::seconds(5)));
    EXPECT_EQ(observerCalls.load(), 1);
    EXPECT_FALSE(store.GetConnectStatus());
}

} // namespace
