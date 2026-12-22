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
#ifndef MF_OPENDCC_ODCC_PP_H
#define MF_OPENDCC_ODCC_PP_H

#include <cstddef>
#include <cstdint>
#include <new>
#include <string>

#include "genetty.h"
#include "odcc_cmd.h"
#include "odcc_cmd_list.h"
#include "odcc_cmd_socket.h"

namespace ock {
namespace openDCC {
constexpr char PP_PARAM_SERVER[] = "server";
constexpr char PP_PARAM_IP[] = "ip";
constexpr char PP_PARAM_PORT[] = "port";
constexpr char PP_PARAM_TYPE[] = "type";
constexpr char PP_PARAM_DETAIL[] = "detail";

constexpr char PP_SERVER_TRUE[] = "true";
constexpr char PP_SERVER_FALSE[] = "false";
constexpr char PP_SERVER_ENUMS[] = "true|false";

constexpr char PP_DETAIL_TRUE[] = "true";
constexpr char PP_DETAIL_FALSE[] = "false";
constexpr char PP_DETAIL_ENUMS[] = "true|false";

constexpr char PP_TYPE_ROCE[] = "roce";
constexpr char PP_TYPE_UB[] = "ub";
constexpr char PP_TYPE_ENUMS[] = "roce|ub";

constexpr char PP_DEFAULT_IP[] = "127.0.0.1";
constexpr uint16_t PP_DEFAULT_PORT = 9010;

class SubCommandPp : public SubCommand {
public:
    SubCommandPp(const std::string &name, const ParamMap &params) noexcept : SubCommand(name, params) {}

protected:
    void SetRules() noexcept override;

    int DoInitialize() noexcept override;

    int DoExecute() noexcept override;

    int CreateSocket() noexcept;

    int CreateGenetty() noexcept;

    int ExchangeGenettyInfo() noexcept;

    int CreateLocalMemory() noexcept;

    int ExchangeMemoryInfo() noexcept;

    int SendMemoryInfo(genetty_memory_segment_t &local) noexcept;

    int ReceiveMemoryInfo(genetty_memory_segment_t &peer) noexcept;

    int PingPong() noexcept;
    int RegisterPingPongBuffers(char *writeAddr, char *readAddr, genetty_memory_segment_t &writeSeg,
                                genetty_memory_segment_t &readSeg) noexcept;
    int PostPingPongOp(void *localAddress, uint32_t lkey, genetty_op_type_t opType, uint64_t usrCtx) noexcept;
    int WaitPingPongCompletion(uint32_t repeat, int32_t expected) noexcept;
    int CheckPingPongBuffer(const char *writeBuffer, const char *readBuffer, size_t size, uint32_t repeat) noexcept;

    void DestroyGenetty() noexcept;

    void DestroySocket() noexcept;

    void DestroyLocalMemory() noexcept;

private:
    bool isServer_ = false;                /* run as a server or a client */
    bool detail_ = false;                  /* print detail info or not */
    std::string type_ = PP_TYPE_ROCE; /* transport type, roce or ub */
    std::string ip_ = PP_DEFAULT_IP;  /* ip to listen or connect */
    uint16_t port_ = PP_DEFAULT_PORT; /* port to listen or connect */
    SocketClient *client_ = nullptr;       /* socket client */
    SocketServer *server_ = nullptr;       /* socket server */
    genetty_context_t context_ = nullptr;  /* gentty context handle */
    genetty_t genetty_ = nullptr;          /* genetty handle */
    genetty_cq_t cq_ = nullptr;            /* cq handle */
    void *localAddress_ = nullptr;         /* virtual address of local memory */
    void *remoteAddress_ = nullptr;        /* virtual address of remote memory */
    uint32_t writeLkey_ = 0;               /* local key of write buffer */
    uint32_t readLkey_ = 0;                /* local key of read buffer */
    uint32_t remoteRkey_ = 0;              /* remote key of peer memory */
    uint64_t memorySize_ = 1024;           /* size of remote memory */
};

inline SubCommand *CreatePp(const ParamMap &params)
{
    return new (std::nothrow) SubCommandPp(SUB_CMD_PP, params);
}
} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_ODCC_PP_H
