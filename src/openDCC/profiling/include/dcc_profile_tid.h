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

/**
 * @file dcc_profile_tid.h
 * @brief Trace point ids shared by the openDCC profiling interface.
 *
 * Every id is an index into the per-thread counter array, so all ids must stay below DCC_PROF_TID_MAX.
 */

#ifndef MF_DCC_PROFILE_TID_H
#define MF_DCC_PROFILE_TID_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    GENETTY_VERBS_POST = 0, /* genetty verbs batch post */
    GENETTY_VERBS_POLL,     /* genetty verbs cq poll */
    GENETTY_URMA_POST,      /* genetty urma batch post */
    GENETTY_URMA_POLL,      /* genetty urma jfc poll */
    HCC_SEND_MSG,           /* hcc send one tunnel message */
    HCC_POLL,               /* hcc tunnel poll */

    DCC_PROF_TID_MAX
} dcc_prof_tid_t;

#ifdef __cplusplus
}
#endif

#endif //MF_DCC_PROFILE_TID_H
