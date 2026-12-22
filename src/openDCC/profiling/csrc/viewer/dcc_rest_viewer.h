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

#ifndef MF_DCC_REST_VIEWER_H
#define MF_DCC_REST_VIEWER_H

#include <cstdint>

#include "dcc_rest_server.h"

namespace ock {
namespace openDCC {
namespace profiling {

/* Serves the combined profiling text over HTTP for human readable queries. */
class RestViewer final {
public:
    int Start(uint16_t port, RestServer::Handler handler);
    void Stop() noexcept;

private:
    RestServer server_;
};

} // namespace profiling
} // namespace openDCC
} // namespace ock

#endif //MF_DCC_REST_VIEWER_H
