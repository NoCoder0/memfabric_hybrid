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
#ifndef MF_GENETTY_DL_HCCP_API_H
#define MF_GENETTY_DL_HCCP_API_H

#include <mutex>

#include "hccp_types.h"

#include "under_api/genetty_dl_api.h"

namespace ock {
namespace openDCC {
using RaInit_api = int (*)(HccpRaInitConfig *config);
using RaRdevInit_api = int (*)(int mode, uint32_t notifyType, HccpRdev rdevInfo, void **rdmaHandle);
using RaQpCreate_api = int (*)(void *rdmaHandle, int flag, int qpMode, void **qpHandle);
using RaQpCreateWithAttrs_api = int (*)(void *rdmaHandle, HccpQpExtAttrs *extAttrs, void **qpHandle);
using RaAiQpCreate_api = int (*)(void *rdmaHandle, HccpQpExtAttrs *extAttrs, HccpAiQpInfo *info, void **qpHandle);
using RaSetQpAttrQos_api = int (*)(void *qpHandle, QosAttr *attr);
using RaGetQpAttr_api = int (*)(void *qpHandle, HccpQpAttr *attr);
using RaGetNotifyMrInfo_api = int (*)(void *rdmaHandle, HccpMrInfo *info);
using RaMrReg_api = int (*)(void *qpHandle, HccpMrInfo *info);
using RaQpDestroy_api = int (*)(void *qpHandle);
using RaMrDereg_api = int (*)(void *qpHandle, HccpMrInfo *info);
using RaSocketDeinit_api = int (*)(void *socketHandle);
using RaRdevDeinit_api = int (*)(void *rdmaHandle, uint32_t notifyType);
using RaDeinit_api = int (*)(HccpRaInitConfig *config);
using RaTypicalQpModify_api = int (*)(void *qpHandle, HccpTypicalQp *localQpInfo, HccpTypicalQp *remoteQpInfo);
using RaQpBatchModify_api = int (*)(void *rdmaHandle, void *qpHandle[], uint32_t num, int expectStatus);
using TsdProcessOpen_api = uint32_t (*)(uint32_t deviceId, uint32_t rankSize);

/* the ub ctx interfaces, the ctx handle they share is created by RaCtxInit */
using RaGetDevEidInfoList_api = int (*)(RaInfo info, HccpDevEidInfo infoList[], uint32_t *num);
using RaCtxInit_api = int (*)(CtxInitCfg *cfg, CtxInitAttr *attr, void **ctxHandle);
using RaCtxTokenIdAlloc_api = int (*)(void *ctxHandle, HccpTokenId *info, void **tokenIdHandle);
using RaCtxTokenIdFree_api = int (*)(void *ctxHandle, void *tokenIdHandle);
using RaCtxLmemRegister_api = int (*)(void *ctxHandle, MrRegInfoT *lmemInfo, void **lmemHandle);
using RaCtxLmemUnregister_api = int (*)(void *ctxHandle, void *lmemHandle);
using RaCtxCqCreate_api = int (*)(void *ctxHandle, CqInfoT *info, void **cqHandle);
using RaCtxCqDestroy_api = int (*)(void *ctxHandle, void *cqHandle);
using RaCtxGetTpInfoList_api = int (*)(void *ctxHandle, GetTpCfg *cfg, HccpTpInfo infoList[], uint32_t *num);
using RaCtxQpCreate_api = int (*)(void *ctxHandle, QpCreateAttr *attr, QpCreateInfo *info, void **qpHandle);
using RaCtxQpImport_api = int (*)(void *ctxHandle, QpImportInfoT *qpInfo, void **remQpHandle);

class HccpApi {
public:
    static int RaInit(HccpRaInitConfig *config)
    {
        return RaInit_ptr(config);
    }

    static int RaRdevInit(int mode, uint32_t notifyType, HccpRdev rdevInfo, void **rdmaHandle)
    {
        return RaRdevInit_ptr(mode, notifyType, rdevInfo, rdmaHandle);
    }

    static int RaQpCreate(void *rdmaHandle, int flag, int qpMode, void **qpHandle)
    {
        return RaQpCreate_ptr(rdmaHandle, flag, qpMode, qpHandle);
    }

    static int RaQpCreateWithAttrs(void *rdmaHandle, HccpQpExtAttrs *extAttrs, void **qpHandle)
    {
        return RaQpCreateWithAttrs_ptr(rdmaHandle, extAttrs, qpHandle);
    }

    static int RaAiQpCreate(void *rdmaHandle, HccpQpExtAttrs *extAttrs, HccpAiQpInfo *info, void **qpHandle)
    {
        return RaAiQpCreate_ptr(rdmaHandle, extAttrs, info, qpHandle);
    }

    static int RaSetQpAttrQos(void *qpHandle, QosAttr *attr)
    {
        return RaSetQpAttrQos_ptr(qpHandle, attr);
    }

    static int RaGetQpAttr(void *qpHandle, HccpQpAttr *attr)
    {
        return RaGetQpAttr_ptr(qpHandle, attr);
    }

    static int RaGetNotifyMrInfo(void *rdmaHandle, HccpMrInfo *info)
    {
        return RaGetNotifyMrInfo_ptr(rdmaHandle, info);
    }

    static int RaMrReg(void *qpHandle, HccpMrInfo *info)
    {
        return RaMrReg_ptr(qpHandle, info);
    }

    static int RaQpDestroy(void *qpHandle)
    {
        return RaQpDestroy_ptr(qpHandle);
    }

    static int RaMrDereg(void *qpHandle, HccpMrInfo *info)
    {
        return RaMrDereg_ptr(qpHandle, info);
    }

    static int RaSocketDeinit(void *socketHandle)
    {
        return RaSocketDeinit_ptr(socketHandle);
    }

    static int RaRdevDeinit(void *rdmaHandle, uint32_t notifyType)
    {
        return RaRdevDeinit_ptr(rdmaHandle, notifyType);
    }

    static int RaDeinit(HccpRaInitConfig *config)
    {
        return RaDeinit_ptr(config);
    }

    static int RaTypicalQpModify(void *qpHandle, HccpTypicalQp *localQpInfo, HccpTypicalQp *remoteQpInfo)
    {
        return RaTypicalQpModify_ptr(qpHandle, localQpInfo, remoteQpInfo);
    }

    static int RaQpBatchModify(void *rdmaHandle, void *qpHandle[], uint32_t num, int expectStatus)
    {
        return RaQpBatchModify_ptr(rdmaHandle, qpHandle, num, expectStatus);
    }

    static uint32_t TsdProcessOpen(uint32_t deviceId, uint32_t rankSize)
    {
        return TsdProcessOpen_ptr(deviceId, rankSize);
    }

    static int RaGetDevEidInfoList(RaInfo info, HccpDevEidInfo infoList[], uint32_t *num)
    {
        return RaGetDevEidInfoList_ptr(info, infoList, num);
    }

    static int RaCtxInit(CtxInitCfg *cfg, CtxInitAttr *attr, void **ctxHandle)
    {
        return RaCtxInit_ptr(cfg, attr, ctxHandle);
    }

    static int RaCtxTokenIdAlloc(void *ctxHandle, HccpTokenId *info, void **tokenIdHandle)
    {
        return RaCtxTokenIdAlloc_ptr(ctxHandle, info, tokenIdHandle);
    }

    static int RaCtxTokenIdFree(void *ctxHandle, void *tokenIdHandle)
    {
        return RaCtxTokenIdFree_ptr(ctxHandle, tokenIdHandle);
    }

    static int RaCtxLmemRegister(void *ctxHandle, MrRegInfoT *lmemInfo, void **lmemHandle)
    {
        return RaCtxLmemRegister_ptr(ctxHandle, lmemInfo, lmemHandle);
    }

    static int RaCtxLmemUnregister(void *ctxHandle, void *lmemHandle)
    {
        return RaCtxLmemUnregister_ptr(ctxHandle, lmemHandle);
    }

    static int RaCtxCqCreate(void *ctxHandle, CqInfoT *info, void **cqHandle)
    {
        return RaCtxCqCreate_ptr(ctxHandle, info, cqHandle);
    }

    static int RaCtxCqDestroy(void *ctxHandle, void *cqHandle)
    {
        return RaCtxCqDestroy_ptr(ctxHandle, cqHandle);
    }

    /* RaGetTpInfoList is the legacy name of the same tp list query, the hccp lib exports RaCtxGetTpInfoList */
    static int RaGetTpInfoList(void *ctxHandle, GetTpCfg *cfg, HccpTpInfo infoList[], uint32_t *num)
    {
        return RaCtxGetTpInfoList(ctxHandle, cfg, infoList, num);
    }

    static int RaCtxGetTpInfoList(void *ctxHandle, GetTpCfg *cfg, HccpTpInfo infoList[], uint32_t *num)
    {
        return RaCtxGetTpInfoList_ptr(ctxHandle, cfg, infoList, num);
    }

    static int RaCtxQpCreate(void *ctxHandle, QpCreateAttr *attr, QpCreateInfo *info, void **qpHandle)
    {
        return RaCtxQpCreate_ptr(ctxHandle, attr, info, qpHandle);
    }

    static int RaCtxQpImport(void *ctxHandle, QpImportInfoT *qpInfo, void **remQpHandle)
    {
        return RaCtxQpImport_ptr(ctxHandle, qpInfo, remQpHandle);
    }

    static Result Load() noexcept;
    static void UnLoad() noexcept;

    static bool IsLoaded() noexcept;

private:
    DL_API_DECLARE(RaInit);
    DL_API_DECLARE(RaRdevInit);
    DL_API_DECLARE(RaQpCreate);
    DL_API_DECLARE(RaQpCreateWithAttrs);
    DL_API_DECLARE(RaAiQpCreate);
    DL_API_DECLARE(RaSetQpAttrQos);
    DL_API_DECLARE(RaGetQpAttr);
    DL_API_DECLARE(RaGetNotifyMrInfo);
    DL_API_DECLARE(RaMrReg);
    DL_API_DECLARE(RaQpDestroy);
    DL_API_DECLARE(RaMrDereg);
    DL_API_DECLARE(RaSocketDeinit);
    DL_API_DECLARE(RaRdevDeinit);
    DL_API_DECLARE(RaDeinit);
    DL_API_DECLARE(RaTypicalQpModify);
    DL_API_DECLARE(RaQpBatchModify);
    DL_API_DECLARE(TsdProcessOpen);
    DL_API_DECLARE(RaGetDevEidInfoList);
    DL_API_DECLARE(RaCtxInit);
    DL_API_DECLARE(RaCtxTokenIdAlloc);
    DL_API_DECLARE(RaCtxTokenIdFree);
    DL_API_DECLARE(RaCtxLmemRegister);
    DL_API_DECLARE(RaCtxLmemUnregister);
    DL_API_DECLARE(RaCtxCqCreate);
    DL_API_DECLARE(RaCtxCqDestroy);
    DL_API_DECLARE(RaCtxGetTpInfoList);
    DL_API_DECLARE(RaCtxQpCreate);
    DL_API_DECLARE(RaCtxQpImport);

private:
    static Result LoadRaApi() noexcept;
    static Result LoadTsdApi() noexcept;
    static void UnLoadInner() noexcept;
    static std::mutex LOAD_MUTEX;
    static bool LOADED;
};

inline bool HccpApi::IsLoaded() noexcept
{
    return LOADED;
}
} // namespace openDCC
} // namespace ock

#endif // MF_GENETTY_DL_HCCP_API_H
