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
#include "odcc_pp_hcc_cs.h"

#include <iostream>

namespace ock {
namespace openDCC {
void SubCommandHccPpCs::SetRules() noexcept
{
    /* param rules */
    paramRules_[HCC_PP_PARAM_SERVER] = Param(HCC_PP_PARAM_SERVER, PDT_STR_ENUM, false, HCC_PP_SERVER_FALSE,
                                             HCC_PP_SERVER_ENUMS, "run as a server or a client");
    paramRules_[HCC_PP_PARAM_IP] =
        Param(HCC_PP_PARAM_IP, PDT_STR, false, HCC_PP_DEFAULT_IP, "", "ip to listen or connect");
    paramRules_[HCC_PP_PARAM_PORT] =
        Param(HCC_PP_PARAM_PORT, PDT_INT64, false, HCC_PP_DEFAULT_PORT, 1, UINT16_MAX, "port to listen or connect");

    /* example */
    examples_.push_back(std::string(PROGRAM_NAME) + " " + SUB_CMD_HCC_PP_CS +
                        " --server=true --ip=127.0.0.1 --port=9020");
    examples_.push_back(std::string(PROGRAM_NAME) + " " + SUB_CMD_HCC_PP_CS + " --ip=127.0.0.1 --port=9020");
}

int SubCommandHccPpCs::DoInitialize() noexcept
{
    isServer_ = paramRules_[HCC_PP_PARAM_SERVER].strRule.value == HCC_PP_SERVER_TRUE;
    ip_ = paramRules_[HCC_PP_PARAM_IP].strRule.value;
    port_ = static_cast<uint16_t>(paramRules_[HCC_PP_PARAM_PORT].int64Rule.value);
    return 0;
}

int SubCommandHccPpCs::DoExecute() noexcept
{
    /* the pingpong over hcc client-server will be implemented later */
    std::cout << "Sub command '" << name_ << "' is not implemented yet" << std::endl;
    return 0;
}
} // namespace openDCC
} // namespace ock
