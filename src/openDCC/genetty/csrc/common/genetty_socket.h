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
#ifndef MF_OPENDCC_GENETTY_SOCKET_H
#define MF_OPENDCC_GENETTY_SOCKET_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <netinet/in.h>
#include <ostream>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include "genetty_common_includes.h"

namespace ock {
namespace openDCC {

class TcpSocket;
class TcpServer;
class TcpServerWorker;
using TcpSocketPtr = Ref<TcpSocket>;
using TcpServerPtr = Ref<TcpServer>;
using TcpServerWorkerPtr = Ref<TcpServerWorker>;

struct TcpMessage {
    uint8_t version = 1;   /* version of message */
    uint8_t opcode = 0;    /* op code */
    bool ownData = false;  /* own data or not, is local used */
    int16_t result = 0;    /* result */
    uint32_t dataSize = 0; /* size of data to be sent or received */
    uint32_t crc = 0;      /* reserved for crc  */
    char *data = nullptr;  /* data to be sent or received, owned by this message */

    TcpMessage() = default;
    ~TcpMessage()
    {
        if (ownData) {
            free(data);
            data = nullptr;
        }
    }

    TcpMessage(const TcpMessage &) = delete;
    TcpMessage &operator=(const TcpMessage &) = delete;

    /* a shared dummy message which carries no payload, it must not be modified */
    static TcpMessage Dummy;
};

using TcpMessageHandler = std::function<int32_t(const TcpSocketPtr &socket, TcpMessage &msg, uint32_t)>;
using TcpSocketCreatedHandler = std::function<int32_t(const TcpSocketPtr &socket, uint32_t)>;

struct TcpServerOptions {
    std::string ip;                                         /* ip string */
    uint16_t port;                                          /* port for listen */
    bool startListener = false;                             /* start listen */
    std::string threadNamePrefix = "genetty_";              /* prefix of poll/worker thread names */
    uint8_t workerThreadCount = 4;                          /* thread count */
    TcpMessageHandler messageHandler = nullptr;             /* message handler */
    TcpSocketCreatedHandler socketCreatedHandler = nullptr; /* socket create handler */
};

enum SocketStage {
    STAGE_CONNECTING, /* doing async connection at client */
    STAGE_CONNECTED,  /* connected */
};

/* all output operators of the server types are declared together */
std::ostream &operator<<(std::ostream &os, const TcpMessage &message) noexcept;
std::ostream &operator<<(std::ostream &os, const TcpServerOptions &options) noexcept;

/**
 * @brief One TCP connection, supports blocking send and receive of TcpMessage.
 */
class TcpSocket : public Referable {
public:
    TcpSocket(int fd, bool client) noexcept : fd_(fd), client_(client) {}

    /**
     * @brief Connect to an IPv4 server
     *
     * @param host             [in] IPv4 address of the server
     * @param port             [in] port of the server
     * @return GEN_OK if successful, negative error code if failed
     */
    Result Connect(const std::string &host, uint16_t port);

    /**
     * @brief Close the socket
     */
    void Disconnect();

    /**
     * @brief Blocking send one message
     *
     * @param message          [in] message to be sent, data is owned by the caller
     * @return GEN_OK if successful, negative error code if failed
     */
    Result BlockSend(const TcpMessage &message) noexcept;

    /**
     * @brief Blocking receive one message
     *
     * @param message          [out] message received, data is allocated and owned by the message
     * @return GEN_OK if successful, negative error code if failed
     */
    Result BlockReceive(TcpMessage &message) noexcept;

    /**
     * @brief Fill the local ip:port string from the socket fd, a warning is logged if it fails
     *
     * @param fd               [in] socket fd
     */
    void SetMyIpPort(int fd) noexcept;

    /**
     * @brief Fill the peer ip:port string from the socket fd, a warning is logged if it fails
     *
     * @param fd               [in] socket fd
     */
    void SetPeerIpPort(int fd) noexcept;

    /**
     * @brief Get the connection description, formatted as "myIp:myPort to peerIp:peerPort"
     *
     * @return connection description
     */
    std::string GetConnString() noexcept;

    /**
     * @brief Get the fd of the socket
     *
     * @return socket fd, -1 if the socket is not valid
     */
    int Fd() const noexcept;

    /**
     * @brief Check whether the socket is created by Connect
     *
     * @return true if the socket is a client socket, false otherwise
     */
    bool IsClient() const noexcept;

    /**
     * @brief Get the user context 1 bound to the socket
     *
     * @return user context 1, 0 if not bound
     */
    uint64_t UpCtx1() const noexcept;

    /**
     * @brief Bind the user context 1 to the socket
     *
     * @param upCtx1           [in] user context 1
     */
    void UpCtx1(uint64_t upCtx1) noexcept;

private:
    /* set the socket fd blocking or non-blocking */
    static Result SetBlocking(int fd, bool blocking) noexcept;
    /* set FD_CLOEXEC on the socket fd, best effort */
    static void SetCloseOnExec(int fd) noexcept;
    /* close the fd atomically and set it to -1 */
    static void SafeCloseFd(int &fd) noexcept;
    /* read one complete message from the fd */
    Result ReadOneMessage(int fd, TcpMessage &message) noexcept;

private:
    SocketStage stage_ = STAGE_CONNECTING; /* socket stage */
    int fd_ = -1;                          /* fd of the socket */
    bool client_ = true;                   /* true if the socket is created by Connect */
    uint64_t upCtx1_ = 0;                  /* user context 1 bound to the socket, used as tunnel id */
    std::string myIpPort_;                 /* local ip and port, format "ip:port" */
    std::string peerIpPort_;               /* peer ip and port, format "ip:port" */

    friend struct TcpServerWork;
    friend class TcpServer;
    friend class TcpServerWorker;
};

ALWAYS_INLINE std::string TcpSocket::GetConnString() noexcept
{
    return myIpPort_ + " to " + peerIpPort_;
}

ALWAYS_INLINE int TcpSocket::Fd() const noexcept
{
    return fd_;
}

ALWAYS_INLINE bool TcpSocket::IsClient() const noexcept
{
    return client_;
}

ALWAYS_INLINE uint64_t TcpSocket::UpCtx1() const noexcept
{
    return upCtx1_;
}

ALWAYS_INLINE void TcpSocket::UpCtx1(uint64_t upCtx1) noexcept
{
    upCtx1_ = upCtx1;
}

ALWAYS_INLINE void TcpSocket::SafeCloseFd(int &fd) noexcept
{
    if (fd < 0) {
        return;
    }
    int32_t tmpFd = fd;
    if (__sync_bool_compare_and_swap(&fd, tmpFd, -1)) {
        ::close(tmpFd);
    }
}

/**
 * @brief One socket event submitted by the poll thread to a worker.
 */
struct TcpServerWork {
    TcpSocketPtr socket;          /* socket which triggered the event */
    bool connectionEvent = false; /* connection event or data event */
    short revents = 0;            /* poll events of the socket */
};

/**
 * @brief Worker thread that reads one message from the socket and calls the message handler.
 */
class TcpServerWorker final : public Referable {
public:
    /**
     * @brief Create a worker with the given index
     *
     * @param index            [in] worker index
     */
    explicit TcpServerWorker(uint8_t index, const std::string &threadNamePrefix = "genetty_") noexcept
        : index_(index), threadNamePrefix_(threadNamePrefix)
    {}

    /**
     * @brief Stop the worker thread
     */
    ~TcpServerWorker() noexcept override;

private:
    /* start the worker thread */
    Result Start() noexcept;
    /* stop the worker thread */
    void Stop() noexcept;

    /* wait for and process queued works */
    void RunInThread() noexcept;
    /* process one work item */
    void ProcessWork(const TcpServerWork &work) noexcept;

private:
    TcpMessageHandler handler_;                              /* callback to process received message */
    TcpSocketCreatedHandler socketCreatedHandler_ = nullptr; /* socket created handler triggered by connect/accept */
    std::mutex mutex_;                                       /* mutex protecting the work queue and state */
    std::condition_variable cv_;                             /* condition variable for the work queue */
    std::deque<TcpServerWork> works_;                        /* pending socket events */
    bool stopping_ = false;                                  /* worker is stopping */
    bool running_ = false;                                   /* worker thread is running */
    const uint8_t index_;                                    /* worker index */
    const std::string threadNamePrefix_;                     /* prefix of the worker thread name */
    std::thread thread_;                                     /* worker thread */

    friend class TcpServer;
};

/**
 * @brief TCP server that listens for connections, polls socket events and dispatches them to workers.
 */
class TcpServer final : public Referable {
public:
    /**
     * @brief Create an idle TCP server
     */
    TcpServer() = default;

    /**
     * @brief Stop the server and release all resources
     */
    ~TcpServer() noexcept override;

    /**
     * @brief Start the TCP server
     *
     * @param options          [in] server options
     * @return GEN_OK if successful, negative error code if failed
     */
    Result Start(const TcpServerOptions &options) noexcept;

    /**
     * @brief Stop the TCP server, close all sockets and join threads
     */
    void Stop() noexcept;

    /**
     * @brief Connect the server to a peer asynchronously through a new TCP connection
     *
     * @param host             [in] IPv4 address of the peer
     * @param port             [in] port of the peer
     * @param tunnelId         [in] tunnel id bound to the created socket
     * @return GEN_OK if successful, negative error code if failed
     */
    Result ConnectToPeerAsync(const std::string &host, uint16_t port, uint64_t tunnelId) noexcept;

private:
    /* validate server options before starting */
    Result VerifyOptions(const TcpServerOptions &options) noexcept;

    /* create, bind and listen on the given ipv4 address */
    Result ListenIpv4(const std::string &host, uint16_t port) noexcept;

    /* start the listen socket and poll thread */
    Result StartPollThread() noexcept;
    /* stop the poll thread and close the listen fd */
    void StopPollThread() noexcept;
    /* poll socket events and dispatch them */
    void RunInThread() noexcept;

    /* create and start all worker threads */
    Result StartWorkersWithThread() noexcept;
    /* stop all worker threads */
    void StopWorkersWithThread() noexcept;

    /* dispatch one poll event */
    Result HandleOneEvent(int fd, short revents, const TcpSocketPtr &socket) noexcept;
    /* finish the async connect and report it */
    Result HandleConnectEvent(int fd, const TcpSocketPtr &socket, short revents) noexcept;
    /* accept one pending connection */
    Result Accept() noexcept;
    /* submit one work item to a worker */
    Result SubmitWork(const TcpServerWork &work) noexcept;

    /* add a socket to the poll list, caller holds the lock */
    void AddFdAndSocketLocked(int fd, const TcpSocketPtr &socket) noexcept;
    /* remove and close one socket, caller holds the lock */
    void RemoveSocketLocked(int fd) noexcept;
    /* close and clear all sockets, caller holds no lock */
    void ClearAllSocketsUnlocked() noexcept;

private:
    TcpMessageHandler msgHandler_ = nullptr;                 /* callback to process received message */
    TcpSocketCreatedHandler socketCreatedHandler_ = nullptr; /* socket created handler triggered by connect/accept */
    std::vector<std::pair<int, TcpSocketPtr>> fds_;          /* socket fds and sockets to poll */
    bool fdsChanged_ = false;                                /* fds changed and the poll list needs rebuild */
    std::vector<TcpServerWorkerPtr> workers_;                /* worker threads */
    std::mutex mutex_;                                       /* mutex protecting server state */
    bool started_ = false;                                   /* server is started */
    uint8_t workerThreadCount_ = 2;                          /* worker thread count */
    int32_t listenFd_ = -1;                                  /* listen fd, -1 if not listening */
    TcpServerOptions options_;                               /* server options */
    std::atomic<bool> pollStopping_{false};                  /* poll thread should stop */
    std::thread thread_;                                     /* poll thread */
};

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_GENETTY_SOCKET_H
