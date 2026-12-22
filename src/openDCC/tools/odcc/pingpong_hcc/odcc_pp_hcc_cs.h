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
#ifndef MF_OPENDCC_ODCC_PP_HCC_CS_H
#define MF_OPENDCC_ODCC_PP_HCC_CS_H

#include <cstdint>
#include <new>
#include <string>

#include "odcc_cmd.h"
#include "odcc_cmd_list.h"

namespace ock {
namespace openDCC {
constexpr char HCC_PP_PARAM_SERVER[] = "server";
constexpr char HCC_PP_PARAM_IP[] = "ip";
constexpr char HCC_PP_PARAM_PORT[] = "port";

constexpr char HCC_PP_SERVER_TRUE[] = "true";
constexpr char HCC_PP_SERVER_FALSE[] = "false";
constexpr char HCC_PP_SERVER_ENUMS[] = "true|false";

constexpr char HCC_PP_DEFAULT_IP[] = "127.0.0.1";
constexpr uint16_t HCC_PP_DEFAULT_PORT = 9011;

class SubCommandHccPpCs : public SubCommand {
public:
    SubCommandHccPpCs(const std::string &name, const ParamMap &params) noexcept : SubCommand(name, params) {}

protected:
    void SetRules() noexcept override;

    int DoInitialize() noexcept override;

    int DoExecute() noexcept override;

private:
    bool isServer_ = false;               /* run as a server or a client */
    std::string ip_ = HCC_PP_DEFAULT_IP;  /* ip to listen or connect */
    uint16_t port_ = HCC_PP_DEFAULT_PORT; /* port to listen or connect */
};

inline SubCommand *CreateHccPpCs(const ParamMap &params)
{
    return new (std::nothrow) SubCommandHccPpCs(SUB_CMD_HCC_PP_CS, params);
}
} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_ODCC_PP_HCC_CS_H
