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
#include "genetty_dl_hccp_api.h"

#include "genetty_def.h"

namespace ock {
namespace openDCC {
std::mutex HccpApi::LOAD_MUTEX;
bool HccpApi::LOADED = false;

DL_API_DEFINE(HccpApi, RaInit);
DL_API_DEFINE(HccpApi, RaRdevInit);
DL_API_DEFINE(HccpApi, RaQpCreate);
DL_API_DEFINE(HccpApi, RaQpCreateWithAttrs);
DL_API_DEFINE(HccpApi, RaAiQpCreate);
DL_API_DEFINE(HccpApi, RaSetQpAttrQos);
DL_API_DEFINE(HccpApi, RaGetQpAttr);
DL_API_DEFINE(HccpApi, RaGetNotifyMrInfo);
DL_API_DEFINE(HccpApi, RaMrReg);
DL_API_DEFINE(HccpApi, RaQpDestroy);
DL_API_DEFINE(HccpApi, RaMrDereg);
DL_API_DEFINE(HccpApi, RaSocketDeinit);
DL_API_DEFINE(HccpApi, RaRdevDeinit);
DL_API_DEFINE(HccpApi, RaDeinit);
DL_API_DEFINE(HccpApi, RaTypicalQpModify);
DL_API_DEFINE(HccpApi, RaQpBatchModify);
DL_API_DEFINE(HccpApi, TsdProcessOpen);
DL_API_DEFINE(HccpApi, RaGetDevEidInfoList);
DL_API_DEFINE(HccpApi, RaCtxInit);
DL_API_DEFINE(HccpApi, RaCtxTokenIdAlloc);
DL_API_DEFINE(HccpApi, RaCtxTokenIdFree);
DL_API_DEFINE(HccpApi, RaCtxLmemRegister);
DL_API_DEFINE(HccpApi, RaCtxLmemUnregister);
DL_API_DEFINE(HccpApi, RaCtxCqCreate);
DL_API_DEFINE(HccpApi, RaCtxCqDestroy);
DL_API_DEFINE(HccpApi, RaCtxGetTpInfoList);
DL_API_DEFINE(HccpApi, RaCtxQpCreate);
DL_API_DEFINE(HccpApi, RaCtxQpImport);

Result HccpApi::LoadRaApi() noexcept
{
    /* step1: open library file */
    void *handle = dlopen("libra.so", RTLD_NOW | RTLD_NODELETE | RTLD_GLOBAL);
    if (handle == nullptr) {
        GEN_LOG_ERROR("Open libra failed, error(" << dlerror() << ")");
        return GEN_LOAD_LIBRARY_FAILED;
    }

    /* step2: load functions, the hccp library exports them with a camel case symbol name */
    DL_API_LOAD(RaInit);
    DL_API_LOAD(RaRdevInit);
    DL_API_LOAD(RaQpCreate);
    DL_API_LOAD(RaQpCreateWithAttrs);
    DL_API_LOAD(RaAiQpCreate);
    DL_API_LOAD(RaSetQpAttrQos);
    DL_API_LOAD(RaGetQpAttr);
    DL_API_LOAD(RaGetNotifyMrInfo);
    DL_API_LOAD(RaMrReg);
    DL_API_LOAD(RaQpDestroy);
    DL_API_LOAD(RaMrDereg);
    DL_API_LOAD(RaSocketDeinit);
    DL_API_LOAD(RaRdevDeinit);
    DL_API_LOAD(RaDeinit);
    DL_API_LOAD(RaTypicalQpModify);
    DL_API_LOAD(RaQpBatchModify);
    DL_API_LOAD(RaGetDevEidInfoList);
    DL_API_LOAD(RaCtxInit);
    DL_API_LOAD(RaCtxTokenIdAlloc);
    DL_API_LOAD(RaCtxTokenIdFree);
    DL_API_LOAD(RaCtxLmemRegister);
    DL_API_LOAD(RaCtxLmemUnregister);
    DL_API_LOAD(RaCtxCqCreate);
    DL_API_LOAD(RaCtxCqDestroy);
    DL_API_LOAD(RaCtxGetTpInfoList);
    DL_API_LOAD(RaCtxQpCreate);
    DL_API_LOAD(RaCtxQpImport);

    /* step3: close handle */
    dlclose(handle);

    return GEN_OK;
}

Result HccpApi::LoadTsdApi() noexcept
{
    /* step1: open library file */
    void *handle = dlopen("libtsdclient.so", RTLD_NOW | RTLD_NODELETE | RTLD_GLOBAL);
    if (handle == nullptr) {
        GEN_LOG_ERROR("Open libtsdclient failed, error(" << dlerror() << ")");
        return GEN_LOAD_LIBRARY_FAILED;
    }

    /* step2: load functions */
    DL_API_LOAD(TsdProcessOpen);

    /* step3: close handle */
    dlclose(handle);

    return GEN_OK;
}

Result HccpApi::Load() noexcept
{
    std::lock_guard<std::mutex> guard(LOAD_MUTEX);
    if (LOADED) {
        return GEN_OK;
    }

    /* step1: open the library files and load their functions */
    Result result = LoadRaApi();
    if (result == GEN_OK) {
        result = LoadTsdApi();
    }

    if (result != GEN_OK) {
        /* the libra entries are loaded already when the libtsdclient loading fails, so clear all of them */
        UnLoadInner();
        return result;
    }

    /* step2: set loaded */
    LOADED = true;
    return GEN_OK;
}

void HccpApi::UnLoad() noexcept
{
    std::lock_guard<std::mutex> guard(LOAD_MUTEX);
    if (!LOADED) {
        return;
    }

    UnLoadInner();
    LOADED = false;
}

void HccpApi::UnLoadInner() noexcept
{
    DL_API_SET_NULL(RaInit);
    DL_API_SET_NULL(RaRdevInit);
    DL_API_SET_NULL(RaQpCreate);
    DL_API_SET_NULL(RaQpCreateWithAttrs);
    DL_API_SET_NULL(RaAiQpCreate);
    DL_API_SET_NULL(RaSetQpAttrQos);
    DL_API_SET_NULL(RaGetQpAttr);
    DL_API_SET_NULL(RaGetNotifyMrInfo);
    DL_API_SET_NULL(RaMrReg);
    DL_API_SET_NULL(RaQpDestroy);
    DL_API_SET_NULL(RaMrDereg);
    DL_API_SET_NULL(RaSocketDeinit);
    DL_API_SET_NULL(RaRdevDeinit);
    DL_API_SET_NULL(RaDeinit);
    DL_API_SET_NULL(RaTypicalQpModify);
    DL_API_SET_NULL(RaQpBatchModify);
    DL_API_SET_NULL(TsdProcessOpen);
    DL_API_SET_NULL(RaGetDevEidInfoList);
    DL_API_SET_NULL(RaCtxInit);
    DL_API_SET_NULL(RaCtxTokenIdAlloc);
    DL_API_SET_NULL(RaCtxTokenIdFree);
    DL_API_SET_NULL(RaCtxLmemRegister);
    DL_API_SET_NULL(RaCtxLmemUnregister);
    DL_API_SET_NULL(RaCtxCqCreate);
    DL_API_SET_NULL(RaCtxCqDestroy);
    DL_API_SET_NULL(RaCtxGetTpInfoList);
    DL_API_SET_NULL(RaCtxQpCreate);
    DL_API_SET_NULL(RaCtxQpImport);
}
} // namespace openDCC
} // namespace ock
