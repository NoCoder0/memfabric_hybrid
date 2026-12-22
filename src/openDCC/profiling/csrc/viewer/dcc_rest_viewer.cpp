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

#include "dcc_rest_viewer.h"

#include <utility>

namespace ock {
namespace openDCC {
namespace profiling {

int RestViewer::Start(uint16_t port, RestServer::Handler handler)
{
    return server_.Start(port, std::move(handler));
}

void RestViewer::Stop() noexcept
{
    server_.Stop();
}

} // namespace profiling
} // namespace openDCC
} // namespace ock
