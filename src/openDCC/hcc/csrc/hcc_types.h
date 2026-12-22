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

#ifndef MF_OPENDCC_HCC_TYPES_H
#define MF_OPENDCC_HCC_TYPES_H

#include "common/hcc_common_includes.h"
#include "genetty.h"
#include "hcc_def.h"

namespace ock {
namespace openDCC {
constexpr uint64_t INVALID_ID = UINT64_MAX;

/* free the data held by the tunnel info and reset it */
ALWAYS_INLINE void HccFreeTunnelInfo(hcc_tunnel_info_t &info) noexcept
{
    free(info.data);
    info.data = nullptr;
    info.length = 0;
}

/* parse a decimal unsigned 64-bit integer, return false if the text is invalid or out of range */
bool ParseUint64(const std::string &text, uint64_t &value) noexcept;

class Hcc;
class HccCqeSingleHarvester;
class HccCommunicator;
class HccTunnel;
using HccCqeHarvesterPtr = Ref<HccCqeSingleHarvester>;
using HccCommunicatorPtr = Ref<HccCommunicator>;
using HccTunnelPtr = Ref<HccTunnel>;

/**
 * @brief Initialization options of the HCC module, carrying the protocol, vendor, flags and the optional
 *        server-side listen options.
 */
struct HccInitOptions {
    PROTOCOL protocol;
    std::string vendor;
    uint32_t flags;
};

/**
 * @brief Completion queue and device options of a communicator, whose members are aligned with hcc_options_t.
 */
struct HccCqOptions {
    bool enableProfiling = true;          /* enable profiling or not */
    hcc_mode_t mode = TM_ONE_2_ONE;       /* mode one2one or many2many */
    std::string ipMask;                   /* prefer ip and mask */
    uint16_t deviceIndex = 0;             /* device index */
    uint16_t cqCountPerDevice = 1;        /* how many cq for one device */
    hcc_cq_callback cqCallback = nullptr; /* callback if need */
    uint32_t cqDepth = 10240;             /* depth of completion queue */
    bool cqEventPoll = true;              /* event poll or busy poll device */
    bool postWrForWriteImm = false;       /* post wr for write_with_imm or not */
    uint32_t tunnelRqDepth = 2048;        /* depth of receive queue */
};

/**
 * @brief Creation options of a communicator, whose members are aligned with hcc_options_t and hcc_server_options_t.
 */
struct HccCommunicatorOptions {
    /* server options */
    std::string ip;                       /* listen ip */
    uint16_t port = 0;                    /* listen port */
    uint16_t endPort = 9111;              /* end port of auto find port, valid only when autoFindPort is true */
    bool autoFindPort = false;            /* auto find port or not, port is the start port if true */
    bool dontListen = false;              /* don't listen */

    /* cq options */
    HccCqOptions cqOptions;               /* completion queue and device options */

    /* common options */
    PROTOCOL protocol = 0;                /* protocol of the communicator */
    std::string vendor;                   /* vendor of the communicator */
    uint32_t tunnelServiceLevel = 0;      /* service level of tunnel */
    uint32_t tunnelSqDepth = 1024;        /* depth of send queue */
    uint16_t tunnelTimeoutFactor = 0;     /* request timeout factor */
    uint16_t linksCountPerTunnel = 1;     /* links count per tunnel */
    uint32_t flags = 0;                   /* options flags, reserved for now */

    genetty_type_t GetProtocol() const noexcept;
    const std::string &GetVendor() const noexcept;
    bool VerifyProtocol() const noexcept;
    bool VerifyVendor() const noexcept;
};

ALWAYS_INLINE genetty_type_t HccCommunicatorOptions::GetProtocol() const noexcept
{
    if ((protocol & GEN_PROT_HOST_URMA) != 0) {
        return HOST_URMA_GENETTY;
    } else if ((protocol & GEN_PROT_HOST_RDMA) != 0) {
        return HOST_RDMA_GENETTY;
    }
    return GEN_TYPE_INVALID;
}

ALWAYS_INLINE const std::string &HccCommunicatorOptions::GetVendor() const noexcept
{
    return vendor;
}

ALWAYS_INLINE bool HccCommunicatorOptions::VerifyProtocol() const noexcept
{
    constexpr PROTOCOL VALID_PROTOCOLS = GEN_PROT_HOST_RDMA | GEN_PROT_HOST_URMA | GEN_PROT_DEVICE_RDMA |
                                         GEN_PROT_DEVICE_URMA | GEN_PROT_DEVICE_INITIATED_RDMA |
                                         GEN_PROT_DEVICE_INITIATED_URMA;
    return protocol != 0 && (protocol & (protocol - 1)) == 0 && (protocol & ~VALID_PROTOCOLS) == 0;
}

ALWAYS_INLINE bool HccCommunicatorOptions::VerifyVendor() const noexcept
{
    return genetty_vendor_validate(vendor.c_str());
}

std::ostream &operator<<(std::ostream &os, const HccCqOptions &options) noexcept;
std::ostream &operator<<(std::ostream &os, const hcc_server_options_t &options) noexcept;
std::ostream &operator<<(std::ostream &os, const HccCommunicatorOptions &options) noexcept;

HccCommunicatorOptions MakeCommunicatorOptions(const hcc_server_options_t &options, PROTOCOL protocol,
                                               const std::string &vendor) noexcept;

/**
 * @brief Singleton entry of the HCC module, manages the module lifecycle and the lifecycles of P2P and server
 *        communicators.
 */
class Hcc {
public:
    static Hcc &Instance() noexcept
    {
        static Hcc instance;
        return instance;
    }

    /* init and uninit */
    Result Init(const HccInitOptions &options) noexcept;
    void Uninit(uint32_t flags) noexcept;
    PROTOCOL Protocol() const noexcept;
    const std::string &Vendor() const noexcept;

    /* life cycle management of p2p communicator */
    Result CreateP2PCommunicator(const HccCommunicatorOptions &options, hcc_server_t *out) noexcept;
    Result LookupP2PCommunicator(hcc_server_t h, HccCommunicatorPtr &out) noexcept;
    void DestroyP2PCommunicator(hcc_server_t h, uint32_t flags) noexcept;

    /* life cycle management of server communicator */
    Result CreateServerCommunicator(const HccCommunicatorOptions &options, hcc_server_t *out) noexcept;
    Result LookupServerCommunicator(hcc_server_t h, HccCommunicatorPtr &out) noexcept;
    void DestroyServerCommunicator(hcc_server_t h, uint32_t flags) noexcept;

private:
    std::mutex mutex_;
    bool inited_ = false;
    std::atomic<PROTOCOL> protocol_{0};
    std::string vendor_;
    std::map<uintptr_t, HccCommunicatorPtr> p2pCommunicators_;
    std::map<uintptr_t, HccCommunicatorPtr> svrCommunicators_;
};

ALWAYS_INLINE PROTOCOL Hcc::Protocol() const noexcept
{
    return protocol_.load(std::memory_order_acquire);
}

ALWAYS_INLINE const std::string &Hcc::Vendor() const noexcept
{
    return vendor_;
}

/**
 * @brief Abstract communicator that manages tunnels and memory segment registration for either P2P or client-server
 *        mode.
 */
using HccServerTunnelHandler = void (*)(hcc_tunnel_t h, uint64_t ctx, int32_t type);
using HccServerAsyncConnectionHandler = void (*)(hcc_tunnel_t tunnel_handle, uint64_t ctx, int32_t result);

class HccCommunicator : public Referable {
public:
    virtual Result Init(const HccCommunicatorOptions &options) noexcept = 0;
    virtual void UnInit(uint32_t flags) noexcept = 0;

    virtual Result CreateTunnel(hcc_tunnel_options_t *options, HccTunnelPtr &tunnel) = 0;
    virtual Result LookupTunnel(hcc_tunnel_t tunnel, HccTunnelPtr &out) noexcept = 0;
    virtual void DestroyTunnel(hcc_tunnel_t tunnel, uint32_t flags) noexcept = 0;

    virtual Result RegisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept = 0;
    virtual void UnregisterSegment(hcc_mem_segment_t *segment, uint32_t flags) noexcept = 0;

    /**
     * @brief Register the tunnel event handler
     *
     * @param flags            [in] optional flags
     * @param ctx              [in] user context passed back to the callback
     * @param handler          [in] handler invoked with the tunnel handle, user context and event type
     * @return HCC_OK if successful, negative error code if failed
     */
    virtual Result RegisterTunnelHandler(uint32_t flags, uint64_t ctx, HccServerTunnelHandler handler) = 0;

    /**
     * @brief Connect the tunnel synchronously by the URL of the peer server
     *
     * @param tunnel           [in] tunnel to be connected
     * @param url              [in] URL of the peer server
     * @param timeoutMs        [in] connect timeout in milliseconds
     * @param flags            [in] optional flags
     * @return HCC_OK if successful, negative error code if failed
     */
    virtual Result ConnectTunnel(char *url, uint32_t timeoutMs, uint32_t flags, HccTunnelPtr &outTunnel) = 0;

    /**
     * @brief Connect the tunnel asynchronously and report the result through the callback
     *
     * @param tunnel           [in] tunnel to be connected
     * @param url              [in] URL of the peer server
     * @param timeoutMs        [in] connect timeout in milliseconds
     * @param flags            [in] optional flags
     * @param ctx              [in] user context passed back to the callback
     * @param handler          [in] handler invoked with the tunnel handle, user context and connect result
     * @return HCC_OK if successful, negative error code if failed
     */
    virtual Result ConnectTunnelAsync(const std::string &url, uint32_t timeoutMs, uint32_t flags, uint64_t ctx,
                                      HccServerAsyncConnectionHandler handler, HccTunnelPtr &outTunnel) = 0;

    /**
     * @brief Disconnect the tunnel synchronously
     *
     * @param tunnel           [in] tunnel to be disconnected
     * @param flags            [in] optional flags
     */
    virtual void DisconnectTunnel(HccTunnelPtr &tunnel, uint32_t flags) = 0;

    /**
     * @brief Disconnect the tunnel asynchronously and report the result through the callback
     *
     * @param tunnel           [in] tunnel to be disconnected
     * @param flags            [in] optional flags
     * @param ctx              [in] user context passed back to the callback
     * @param handler          [in] handler invoked with the tunnel handle, user context and disconnect result
     * @return HCC_OK if successful, negative error code if failed
     */
    virtual Result DisconnectTunnelAsync(HccTunnelPtr &tunnel, uint32_t flags, uint64_t ctx,
                                         HccServerAsyncConnectionHandler handler) = 0;

    void GenId() noexcept;
    uint64_t Id() const noexcept;
    hcc_mode_t Mode() const noexcept;

protected:
    uint64_t id_ = INVALID_ID;       /* generated id */
    std::mutex mutex_;               /* mutex */
    bool inited_ = false;            /* inited or not */
    HccCommunicatorOptions options_; /* options */

private:
    static std::atomic<uint64_t> NEXT_ID;
};

ALWAYS_INLINE uint64_t HccCommunicator::Id() const noexcept
{
    return id_;
}

ALWAYS_INLINE hcc_mode_t HccCommunicator::Mode() const noexcept
{
    return options_.cqOptions.mode;
}

/**
 * @brief Maps a genetty context to its registered memory segments, the caller must hold the lock when accessing it.
 */
class HccContext2MemSegMap {
public:
    Result LookupNoLock(genetty_context_t, hcc_mem_segment_t &seg) noexcept;
    Result PutNoLock(genetty_context_t, const hcc_mem_segment_t &seg) noexcept;
    Result RemoveNoLock(genetty_context_t, hcc_mem_segment_t &seg) noexcept;

private:
    std::map<genetty_context_t, std::map<uint64_t, hcc_mem_segment_t>> segments_; /* key is segment address */
};

} // namespace openDCC
} // namespace ock

#endif // MF_OPENDCC_HCC_TYPES_H
