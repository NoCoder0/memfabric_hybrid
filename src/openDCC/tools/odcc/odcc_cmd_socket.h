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
#ifndef OPEN_DCC_TOOLS_ODCC_CMD_SOCKET_H
#define OPEN_DCC_TOOLS_ODCC_CMD_SOCKET_H

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <string>

namespace ock {
namespace openDCC {
class SocketClient {
public:
    int32_t Connect(const std::string &ip, uint16_t port) noexcept;
    size_t Send(void *buffer, size_t size) noexcept;
    size_t Receive(void *buffer, size_t size) noexcept;
    void Close() noexcept;

private:
    int fd_ = -1; /* fd after connected */
};

class SocketServer {
public:
    int32_t ListenAndAccept(const std::string &ip, uint16_t port) noexcept;
    size_t Send(void *buffer, size_t size) noexcept;
    size_t Receive(void *buffer, size_t size) noexcept;
    void Close() noexcept;

private:
    int listenPort_ = 9010; /* listen port */
    int listenFd_ = -1;     /* listen fd */
    int acceptedFd_ = -1;   /* accept fd */
};

/**
 * @brief Connect to the given tcp server, the previous connection is closed first
 *
 * @param ip               [in] ip of the server
 * @param port             [in] port of the server
 * @return 0 if successful, -1 if failed with errno set
 */
inline int32_t SocketClient::Connect(const std::string &ip, uint16_t port) noexcept
{
    if (ip.empty() || port == 0) {
        errno = EINVAL;
        return -1;
    }

    Close();

    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }

    struct sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        ::close(fd);
        errno = EINVAL;
        return -1;
    }

    int result;
    do {
        result = ::connect(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr));
    } while (result < 0 && errno == EINTR);
    if (result < 0) {
        ::close(fd);
        return -1;
    }

    fd_ = fd;
    return 0;
}

/**
 * @brief Send exactly the given bytes, blocking until all of them are sent or an error occurs
 *
 * @param buffer           [in] data to be sent
 * @param size             [in] size of the data
 * @return the bytes actually sent, less than size if failed
 */
inline size_t SocketClient::Send(void *buffer, size_t size) noexcept
{
    if (fd_ < 0 || (buffer == nullptr && size != 0)) {
        errno = EINVAL;
        return 0;
    }

    const char *data = static_cast<const char *>(buffer);
    size_t sent = 0;
    while (sent < size) {
        ssize_t count;
        do {
            count = ::send(fd_, data + sent, size - sent, MSG_NOSIGNAL);
        } while (count < 0 && errno == EINTR);
        if (count <= 0) {
            break;
        }

        sent += static_cast<size_t>(count);
    }

    return sent;
}

/**
 * @brief Receive exactly the given bytes, blocking until all of them are received or an error occurs
 *
 * @param buffer           [out] buffer to store the received data
 * @param size             [in] size of the buffer
 * @return the bytes actually received, less than size if the peer closed or failed
 */
inline size_t SocketClient::Receive(void *buffer, size_t size) noexcept
{
    if (fd_ < 0 || (buffer == nullptr && size != 0)) {
        errno = EINVAL;
        return 0;
    }

    char *data = static_cast<char *>(buffer);
    size_t received = 0;
    while (received < size) {
        ssize_t count;
        do {
            count = ::recv(fd_, data + received, size - received, 0);
        } while (count < 0 && errno == EINTR);
        if (count <= 0) {
            break;
        }

        received += static_cast<size_t>(count);
    }

    return received;
}

inline void SocketClient::Close() noexcept
{
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

/**
 * @brief Listen on the given ip and port, then block until one client is accepted, the previous listener
 *        and connection are closed first so that this function can be called repeatedly
 *
 * @param ip               [in] ip to be listened, e.g. "0.0.0.0"
 * @param port             [in] port to be listened
 * @return 0 if successful, -1 if failed with errno set
 */
inline int32_t SocketServer::ListenAndAccept(const std::string &ip, uint16_t port) noexcept
{
    if (ip.empty() || port == 0) {
        errno = EINVAL;
        return -1;
    }

    /* close the previous listener and connection, so that listening again is supported */
    Close();

    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }

    int reuse = 1;
    if (::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        ::close(fd);
        return -1;
    }

    struct sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
        ::close(fd);
        errno = EINVAL;
        return -1;
    }

    if (::bind(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) < 0) {
        ::close(fd);
        return -1;
    }

    if (::listen(fd, SOMAXCONN) < 0) {
        ::close(fd);
        return -1;
    }

    listenPort_ = static_cast<int>(port);
    listenFd_ = fd;

    int accepted;
    do {
        accepted = ::accept(fd, nullptr, nullptr);
    } while (accepted < 0 && errno == EINTR);
    if (accepted < 0) {
        ::close(listenFd_);
        listenFd_ = -1;
        return -1;
    }

    acceptedFd_ = accepted;
    return 0;
}

/**
 * @brief Send exactly the given bytes to the accepted client, blocking until all of them are sent
 *
 * @param buffer           [in] data to be sent
 * @param size             [in] size of the data
 * @return the bytes actually sent, less than size if failed
 */
inline size_t SocketServer::Send(void *buffer, size_t size) noexcept
{
    if (acceptedFd_ < 0 || (buffer == nullptr && size != 0)) {
        errno = EINVAL;
        return 0;
    }

    const char *data = static_cast<const char *>(buffer);
    size_t sent = 0;
    while (sent < size) {
        ssize_t count;
        do {
            count = ::send(acceptedFd_, data + sent, size - sent, MSG_NOSIGNAL);
        } while (count < 0 && errno == EINTR);
        if (count <= 0) {
            break;
        }

        sent += static_cast<size_t>(count);
    }

    return sent;
}

/**
 * @brief Receive exactly the given bytes from the accepted client, blocking until all of them are received
 *
 * @param buffer           [out] buffer to store the received data
 * @param size             [in] size of the buffer
 * @return the bytes actually received, less than size if the peer closed or failed
 */
inline size_t SocketServer::Receive(void *buffer, size_t size) noexcept
{
    if (acceptedFd_ < 0 || (buffer == nullptr && size != 0)) {
        errno = EINVAL;
        return 0;
    }

    char *data = static_cast<char *>(buffer);
    size_t received = 0;
    while (received < size) {
        ssize_t count;
        do {
            count = ::recv(acceptedFd_, data + received, size - received, 0);
        } while (count < 0 && errno == EINTR);
        if (count <= 0) {
            break;
        }

        received += static_cast<size_t>(count);
    }

    return received;
}

inline void SocketServer::Close() noexcept
{
    if (acceptedFd_ >= 0) {
        ::close(acceptedFd_);
        acceptedFd_ = -1;
    }

    if (listenFd_ >= 0) {
        ::close(listenFd_);
        listenFd_ = -1;
    }
}
} // namespace openDCC
} // namespace ock

#endif // OPEN_DCC_TOOLS_ODCC_CMD_SOCKET_H
