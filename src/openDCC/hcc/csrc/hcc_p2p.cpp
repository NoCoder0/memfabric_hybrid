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
#include "hcc_p2p.h"
#include "common/hcc_common_includes.h"
#include "hcc_types.h"
#include "hcc_types_tunnel.h"

#include <cstring>

namespace ock {
namespace openDCC {
#ifdef __cplusplus
extern "C" {
#endif

void hcc_options_init(hcc_options_t *options)
{
    HCC_ASSERT_MSG_NO_RETURN(options != nullptr, "Init options failed as param(options) is null");

    (void)memset(options, 0, sizeof(*options));
    options->mode = TM_ONE_2_ONE;
    options->enable_profiling = true;
    options->device_selection.ip_mask = nullptr;
    options->cq_count_per_device = 1;
    options->cq_callback = nullptr;
    options->cq_depth = 10240;
    options->cq_event_poll = true;
    options->post_wr_for_write_imm = false;
    options->tunnel_service_level = 0;
    options->tunnel_sq_depth = 1024;
    options->tunnel_rq_depth = 2048;
    options->tunnel_timeout_factor = 0;
    options->links_count_per_tunnel = 1;
    options->flags = 0;
}

hcc_t hcc_create(PROTOCOL protocol, const char *vendor, hcc_options_t *options)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(protocol != 0, "Create communicator failed as param(protocol) is 0", nullptr);
    HCC_ASSERT_MSG_RETURN(vendor != nullptr, "Create communicator failed as param(vendor) is null", nullptr);
    HCC_ASSERT_MSG_RETURN(options != nullptr, "Create communicator failed as param(options) is null", nullptr);

    /* step2: initialize the hcc module */
    HccInitOptions initOptions{protocol, vendor, 0};
    Result result = Hcc::Instance().Init(initOptions);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Create communicator failed as hcc init failed, protocol(" << protocol << "), vendor(" << vendor
                                                                                 << "), result(" << result << ")");
        return nullptr;
    }

    /* step3: create the p2p communicator */
    hcc_server_options_t serverOptions{};
    serverOptions.options = *options;
    HccCommunicatorOptions commOptions = MakeCommunicatorOptions(serverOptions, protocol, vendor);
    hcc_server_t handle = nullptr;
    result = Hcc::Instance().CreateP2PCommunicator(commOptions, &handle);
    if (result != HCC_OK) {
        HCC_LOG_ERROR("Create communicator failed as create communicator failed, mode(" << options->mode << "), result("
                                                                                        << result << ")");
        return nullptr;
    }

    return handle;
}

void hcc_destroy(hcc_t *handle, uint32_t flags)
{
    /* step1: check param */
    HCC_ASSERT_MSG_NO_RETURN(handle != nullptr, "Destroy communicator failed as param(handle) is null");
    if (*handle == nullptr) {
        return;
    }

    /* step2: destroy the p2p communicator and reset the handle */
    Hcc::Instance().DestroyP2PCommunicator(*handle, flags);
    *handle = nullptr;
}

int32_t hcc_memory_register(hcc_t *handle, hcc_mem_segment_t *segment, uint32_t flags)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(handle != nullptr, "Register memory failed as param(handle) is null", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(segment != nullptr, "Register memory failed as param(segment) is null", HCC_INVALID_PARAM);

    /* step2: lookup the p2p communicator */
    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupP2PCommunicator(*handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Register memory failed as communicator not found, handle(" << *handle << "), result(" << result
                                                                                  << ")");
        return result != HCC_OK ? result : HCC_NOT_FOUND;
    }

    /* step3: register the memory segment */
    return communicator->RegisterSegment(segment, flags);
}

void hcc_memory_unregister(hcc_t *handle, hcc_mem_segment_t *segment, uint32_t flags)
{
    /* step1: check param */
    HCC_ASSERT_MSG_NO_RETURN(handle != nullptr, "Unregister memory failed as param(handle) is null");
    HCC_ASSERT_MSG_NO_RETURN(segment != nullptr, "Unregister memory failed as param(segment) is null");

    /* step2: lookup the p2p communicator */
    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupP2PCommunicator(*handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Unregister memory failed as communicator not found, handle(" << *handle << "), result(" << result
                                                                                    << ")");
        return;
    }

    /* step3: unregister the memory segment */
    communicator->UnregisterSegment(segment, flags);
}

void hcc_tunnel_options_init(hcc_tunnel_options_t *options)
{
    HCC_ASSERT_MSG_NO_RETURN(options != nullptr, "Init tunnel options failed as param(options) is null");

    (void)memset(options, 0, sizeof(*options));
    options->sq_depth = 1024;
    options->rq_depth = 2048;
    options->timeout_factor = 0;
    options->flags = 0;
}

hcc_tunnel_t hcc_tunnel_create(hcc_t tunnel_handle, hcc_tunnel_options_t *options)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(tunnel_handle != nullptr, "Create tunnel failed as param(tunnel_handle) is null", nullptr);
    HCC_ASSERT_MSG_RETURN(options != nullptr, "Create tunnel failed as param(options) is null", nullptr);

    /* step2: lookup the p2p communicator */
    HccCommunicatorPtr communicator;
    Result result = Hcc::Instance().LookupP2PCommunicator(tunnel_handle, communicator);
    if (UNLIKELY(result != HCC_OK || communicator == nullptr)) {
        HCC_LOG_ERROR("Create tunnel failed as communicator not found, handle(" << tunnel_handle << "), result("
                                                                                << result << ")");
        return nullptr;
    }

    /* step3: create the tunnel on the communicator */
    HccTunnelPtr tunnel;
    result = communicator->CreateTunnel(options, tunnel);
    if (UNLIKELY(result != HCC_OK || tunnel == nullptr)) {
        HCC_LOG_ERROR("Create tunnel failed as create failed, handle(" << tunnel_handle << "), result(" << result
                                                                       << ")");
        return nullptr;
    }

    /* step4: return the tunnel handle */
    return tunnel.Get();
}

void hcc_tunnel_destroy(hcc_tunnel_t tunnel_handle, uint32_t flags)
{
    /* step1: check param */
    HCC_ASSERT_MSG_NO_RETURN(tunnel_handle != nullptr, "Destroy tunnel failed as param(tunnel_handle) is null");

    /* step2: get the communicator which owns the tunnel */
    auto *tunnel = static_cast<HccTunnel *>(tunnel_handle);
    HccCommunicatorPtr communicator = tunnel->Communicator();
    if (UNLIKELY(communicator == nullptr)) {
        HCC_LOG_ERROR("Destroy tunnel failed as communicator is null, handle(" << tunnel_handle << ")");
        return;
    }

    /* step3: destroy the tunnel by the communicator */
    communicator->DestroyTunnel(tunnel_handle, flags);
}

int32_t hcc_tunnel_export(hcc_tunnel_t tunnel_handle, uint32_t flags, hcc_tunnel_info_t *tunnel_info)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(tunnel_handle != nullptr, "Export tunnel info failed as param(tunnel_handle) is null",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(tunnel_info != nullptr, "Export tunnel info failed as param(tunnel_info) is null",
                          HCC_INVALID_PARAM);

    /* step2: export the link info by the tunnel */
    auto *tunnel = static_cast<HccTunnel *>(tunnel_handle);
    return tunnel->ExportLinkInfo(flags, tunnel_info);
}

int32_t hcc_tunnel_import(hcc_tunnel_t tunnel_handle, uint32_t flags, hcc_tunnel_info_t *tunnel_info)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(tunnel_handle != nullptr, "Import tunnel info failed as param(tunnel_handle) is null",
                          HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(tunnel_info != nullptr, "Import tunnel info failed as param(tunnel_info) is null",
                          HCC_INVALID_PARAM);

    /* step2: import the link info by the tunnel */
    auto *tunnel = static_cast<HccTunnel *>(tunnel_handle);
    return tunnel->ImportLinkInfo(flags, tunnel_info);
}

void hcc_tunnel_free_link_info(hcc_tunnel_info_t *tunnel_info)
{
    if (UNLIKELY(tunnel_info == nullptr)) {
        return;
    }

    HccFreeTunnelInfo(*tunnel_info);
}

int32_t hcc_tunnel_batch_post(hcc_tunnel_t handle, hcc_batch_op_data_t *op_data, uint32_t batchSize,
                              hcc_batch_op_options_t *options)
{
    /* step1: check param */
    HCC_ASSERT_MSG_RETURN(handle != nullptr, "Batch post failed as param(handle) is null", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(op_data != nullptr, "Batch post failed as param(op_data) is null", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(batchSize != 0, "Batch post failed as param(batchSize) is 0", HCC_INVALID_PARAM);
    HCC_ASSERT_MSG_RETURN(options != nullptr, "Batch post failed as param(options) is null", HCC_INVALID_PARAM);

    /* step2: post the batch operations by the tunnel */
    auto *tunnel = static_cast<HccTunnel *>(handle);
    return tunnel->BatchPost(op_data, batchSize, options);
}

#ifdef __cplusplus
}
#endif
} // namespace openDCC
} // namespace ock
