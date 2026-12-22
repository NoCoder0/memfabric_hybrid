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
#ifndef MF_OPENDCC_HCC_H
#define MF_OPENDCC_HCC_H

#include "hcc_def.h"
#include "hcc_p2p.h"
#include "hcc_cs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Set a custom logger callback for HCC (Host Centric Communicator)
 *
 * @param logger           [in] logger callback, level is the log level and msg carries the log message
 */
void hcc_set_log_func(void (*logger)(int32_t level, const char *msg));

/**
 * @brief Set the log level of HCC (Host Centric Communicator), logs below this level are not output
 *
 * @param level            [in] log level, 0:debug 1:info 2:warn 3:error
 */
void hcc_set_log_level(int32_t level);

#ifdef __cplusplus
}
#endif

#endif // MF_OPENDCC_HCC_H
