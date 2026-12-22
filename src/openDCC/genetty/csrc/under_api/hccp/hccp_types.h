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

/*
 * The definitions in this file are extracted from the hccp headers of the rdma agent,
 * hccp.h and hccp_common.h. Only the types required by genetty_dl_hccp_api.h and their
 * transitive dependencies are kept, so that genetty does not need the hccp headers
 * shipped with the Ascend driver to build.
 *
 * The ibv types embedded in HccpQpExtAttrs are kept in verbs_types.h, so that only one
 * definition of them exists in genetty.
 */

#ifndef MF_GENETTY_HCCP_TYPES_H
#define MF_GENETTY_HCCP_TYPES_H

#include <netinet/in.h>

#include <cstdint>

#include "under_api/verbs/verbs_types.h"

namespace ock {
namespace openDCC {
constexpr uint32_t HCCP_GID_RAW_LEN = 16U;
constexpr uint32_t HCCP_HYPER_FEATURE_BYTES = 64U;
constexpr uint32_t HCCP_QOS_ATTR_RESERVED = 6;
constexpr uint32_t HCCP_QP_EXT_ATTR_RESERVED = 29;
constexpr uint32_t HCCP_AI_QP_INFO_RESERVED = 8;
constexpr uint32_t HCCP_TYPICAL_QP_RESERVED = 14U;

/**
 * @ingroup libinit
 * hccp operating environment
 */
enum HccpNetworkMode {
    NETWORK_PEER_ONLINE = 0, /**< Third-party online mode */
    NETWORK_OFFLINE,         /**< offline mode */
    NETWORK_ONLINE,          /**< online mode */
};

/**
 * @ingroup libinit
 * ip address
 */
union HccpIpAddr {
    struct in_addr addr;
    struct in6_addr addr6;
};

/**
 * @ingroup libinit
 * hccp init info
 */
struct HccpRdev {
    uint32_t phyId; /**< physical device id */
    int family;     /**< AF_INET(ipv4) or AF_INET6(ipv6) */
    HccpIpAddr localIp;
};

/**
 * @ingroup libinit
 * Configuration of rdma agent initialization
 */
struct HccpRaInitConfig {
    uint32_t phyId;        /**< physical device id */
    uint32_t nicPosition;  /**< reference to HccpNetworkMode */
    int hdcType;           /**< reference to drvHdcServiceType */
    bool enable_hdc_async; /**< true will init an extra HDC session for async APIs */
};

/**
 * @ingroup librdma
 * Flag of mr access
 */
enum HccpMrAccessFlags {
    RA_ACCESS_LOCAL_WRITE = 1,         /**< mr local write access */
    RA_ACCESS_REMOTE_WRITE = (1 << 1), /**< mr remote write access */
    RA_ACCESS_REMOTE_READ = (1 << 2),  /**< mr remote read access */
    RA_ACCESS_NORMAL = 7,              /* RA_ACCESS_LOCAL_WRITE | RA_ACCESS_REMOTE_WRITE | RA_ACCESS_REMOTE_READ */
    RA_ACCESS_REDUCE = (1 << 8),
};

/**
 * @ingroup librdma
 * memory region info
 */
struct HccpMrInfo {
    void *addr;              /**< starting address of mr */
    unsigned long long size; /**< size of mr */
    int access;              /**< access of mr, reference to HccpMrAccessFlags */
    unsigned int lkey;       /**< local addr access key */
    unsigned int rkey;       /**< remote addr access key */
};

struct HccpCqExtAttr {
    int sendCqDepth;
    int recvCqDepth;
    int sendCqCompVector;
    int recvCqCompVector;
};

union ai_data_plane_cstm_flag {
    struct {
        uint32_t cq_cstm : 1; /* 0: hccp poll cq; 1: caller poll cq */
        uint32_t reserved : 31;
    } bs;
    uint32_t value;
};

struct HccpQpExtAttrs {
    int qpMode;
    // cq attr
    HccpCqExtAttr cqAttr;
    // qp attr
    struct ibv_qp_init_attr qp_attr;
    // version control and reserved
    int version;
    int mem_align; // 0,1:4KB, 2:2MB
    uint32_t udp_sport;
    union ai_data_plane_cstm_flag data_plane_flag; // only valid in ra_ai_qp_create
    uint32_t reserved[HCCP_QP_EXT_ATTR_RESERVED];
};

struct ai_data_plane_wq {
    unsigned wqn;
    unsigned long long buf_addr;
    unsigned int wqebb_size;
    unsigned int depth;
    unsigned long long head_addr;
    unsigned long long tail_addr;
    unsigned long long swdb_addr;
    unsigned long long db_reg;
    unsigned int reserved[HCCP_AI_QP_INFO_RESERVED];
};

struct ai_data_plane_cq {
    unsigned int cqn;
    unsigned long long buf_addr;
    unsigned int cqe_size;
    unsigned int depth;
    unsigned long long head_addr;
    unsigned long long tail_addr;
    unsigned long long swdb_addr;
    unsigned long long db_reg;
    unsigned int reserved[2U];
};

struct ai_data_plane_info {
    struct ai_data_plane_wq sq;
    struct ai_data_plane_wq rq;
    struct ai_data_plane_cq scq;
    struct ai_data_plane_cq rcq;
    unsigned int reserved[HCCP_AI_QP_INFO_RESERVED];
};

struct HccpAiQpInfo {
    unsigned long long aiQpAddr; // refer to struct ibv_qp *
    unsigned int sqIndex;        // index of sq
    unsigned int dbIndex;        // index of db

    // below cq related info valid when data_plane_flag.bs.cq_cstm was 1
    unsigned long long ai_scq_addr; // refer to struct ibv_cq *scq
    unsigned long long ai_rcq_addr; // refer to struct ibv_cq *rcq
    struct ai_data_plane_info data_plane_info;
};

/**
 * @ingroup librdma
 * vendor private feature data of a qp
 */
struct HccpHyperFeature {
    char rawData[HCCP_HYPER_FEATURE_BYTES];
};

/**
 * @ingroup librdma
 * qos attr of qp
 */
struct QosAttr {
    unsigned char tc; /**< traffic class */
    unsigned char sl; /**< priority(service level) */
    unsigned char reserved[HCCP_QOS_ATTR_RESERVED];
};

/**
 * @ingroup librdma
 * typical qp info used to modify a qp
 */
struct HccpTypicalQp {
    uint32_t qpn;
    uint32_t psn;
    uint32_t gidIdx;
    uint8_t resv1[4U]; // for compatibility issue
    uint8_t gid[HCCP_GID_RAW_LEN];
    uint32_t tc; // tc must be consistent with RaSetQpAttrQos in hyper roce
    uint32_t sl; // sl must be consistent with RaSetQpAttrQos in hyper roce
    uint32_t retryCnt;
    uint32_t retryTime;
    // version control and reserved
    int version;
    HccpHyperFeature feature;
    uint32_t udpSport;
    uint32_t lagPort;
    uint32_t reserved[HCCP_TYPICAL_QP_RESERVED];
    uint8_t resv2[4U]; // for compatibility issue
};

/**
 * @ingroup librdma
 * qp attr queried from a qp
 */
struct HccpQpAttr {
    unsigned int qpn;
    unsigned int udpSport;
    unsigned int psn;
    unsigned int gidIdx;
    unsigned char gid[HCCP_GID_RAW_LEN];
    int pathMtu;
    uint64_t vendorPrivInfo;
    HccpHyperFeature feature; // depend on RaSetQpAttrQos
};

/*
 * Types of the ub (ctx) interfaces, extracted from hccp_ctx.h and hccp_ctx_tp.h.
 */
constexpr uint32_t HCCP_DEV_EID_INFO_MAX_NAME = 64;
constexpr uint32_t HCCP_MEM_KEY_SIZE = 128;
constexpr uint32_t HCCP_DEV_QP_KEY_SIZE = 64;

/**
 * @ingroup libinit
 * rdma/ub gid/eid
 */
union HccpEid {
    uint8_t raw[16U]; /* Network Order */
    struct {
        uint64_t reserved; /* If IPv4 mapped to IPv6, == 0 */
        uint32_t prefix;   /* If IPv4 mapped to IPv6, == 0x0000ffff */
        uint32_t addr;     /* If IPv4 mapped to IPv6, == IPv4 addr */
    } in4;
    struct {
        uint64_t subnetPrefix;
        uint64_t interfaceId;
    } in6;
};

/**
 * @ingroup libinit
 * hccp support protocol type
 */
enum TransportModeT {
    CONN_RM = 1, /**< only for UB, Reliable Message */
};

/**
 * @ingroup libinit
 * info need of rdma_agent
 */
struct RaInfo {
    int mode;           /**< reference to HccpNetworkMode */
    unsigned int phyId; /**< physical device id */
};

/**
 * @ingroup libudma
 * dev eid info of a device
 */
struct HccpDevEidInfo {
    char name[HCCP_DEV_EID_INFO_MAX_NAME];
    uint32_t type;
    uint32_t eidIndex;
    union HccpEid eid;
    uint32_t dieId;
    uint32_t chipId;
    uint32_t funcId;
    uint32_t devFeature;
};

/**
 * @ingroup libudma
 * ctx initialization configuration
 */
struct CtxInitCfg {
    int mode; /**< reference to HccpNetworkMode */
};

struct CtxInitAttr {
    unsigned int phyId; /**< physical device id */
    union {
        struct {
            uint32_t eidIndex;
            uint32_t resv0;
            union HccpEid eid;
        } ub;
    };
    uint32_t resv[16U];
};

/**
 * @ingroup libudma
 * key of a memory region
 */
struct MemKey {
    // RDMA: 4Bytes for uint32_t rkey
    // UB: 52Bytes for urma_seg_t seg
    uint8_t value[HCCP_MEM_KEY_SIZE];
    uint8_t size;
};

struct HccpMemInfo {
    uint64_t addr;
    uint64_t size;
};

union RegSegFlag {
    struct {
        uint32_t tokenPolicy : 3; /**< refer to urma_token_policy */
        uint32_t cacheable : 1;   /* 0: URMA_NON_CACHEABLE, 1: URMA_CACHEABLE */
        uint32_t dsva : 1;
        uint32_t access : 6;       /**< refer to urma_seg_access_flags */
        uint32_t nonPin : 1;       /* 0: segment pages pinned, 1: segment pages non-pinned */
        uint32_t userIova : 1;     /* 0: segment without user iova addr, 1: with user iova addr */
        uint32_t tokenIdValid : 1; /* 0: token id in cfg is invalid, 1: token id in cfg is valid */
        uint32_t reserved : 18;
    } bs;
    uint32_t value;
};

struct MemRegAttr {
    struct HccpMemInfo mem;
    union {
        struct {
            union RegSegFlag flags;
            uint32_t tokenValue; /**< refer to urma_token_t */
            void *tokenIdHandle; /**< NULL means unspecified, valid if flags.tokenIdValid been set */
        } ub;
    };
    uint32_t resv[8U];
};

struct MemRegInfo {
    struct MemKey key;
    union {
        struct {
            uint32_t tokenId;
            uint64_t targetSegHandle; /**< refer to urma_target_seg_t */
        } ub;
    };
    uint32_t resv[8U];
};

/**
 * @ingroup libudma
 * local memory registration info
 */
struct MrRegInfoT {
    struct MemRegAttr in;
    struct MemRegInfo out;
};

/**
 * @ingroup libudma
 * token id info
 */
struct HccpTokenId {
    uint32_t tokenId;
};

enum JfcMode {
    JFC_MODE_NORMAL = 0,          /* jetty mode: JETTY_MODE_URMA_NORMAL and JETTY_MODE_USER_CTL_NORMAL */
    JFC_MODE_STARS_POLL = 1,      /* jetty mode: JETTY_MODE_CACHE_LOCK_DWQE and JETTY_MODE_USER_CTL_NORMAL */
    JFC_MODE_CCU_POLL = 2,        /* jetty mode: JETTY_MODE_CCU */
    JFC_MODE_USER_CTL_NORMAL = 3, /* jetty mode: JETTY_MODE_USER_CTL_NORMAL */
    JFC_MODE_MAX
};

union JfcFlag {
    struct {
        uint32_t lockFree : 1;
        uint32_t jfcInline : 1;
        uint32_t reserved : 30;
    } bs;
    uint32_t value;
};

struct CqCreateAttr {
    void *chanHandle;
    uint32_t depth;
    union {
        struct {
            uint64_t userCtx;
            enum JfcMode mode;
            uint32_t ceqn;
            union JfcFlag flag; /**< refer to urma_jfc_flag_t */
            struct {
                bool valid;
                uint32_t cqeFlag; /* whether the jfc handles the current die or cross-die CCU CQE */
            } ccuExCfg;
        } ub;
    };
};

struct CqCreateInfo {
    uint64_t va; /**< refer to struct urma_jfc *, struct ibv_cq * */
    uint32_t id; /**< jfc id */
    uint32_t cqeSize;
    uint64_t bufAddr;
    uint64_t swdbAddr;
};

/**
 * @ingroup libudma
 * jfc/cq create info
 */
struct CqInfoT {
    struct CqCreateAttr in;
    struct CqCreateInfo out;
};

enum JettyMode {
    JETTY_MODE_URMA_NORMAL = 0,     /* jetty_id belongs to [0, 1023] */
    JETTY_MODE_CACHE_LOCK_DWQE = 1, /* jetty_id belongs to [1216, 5311] */
    JETTY_MODE_CCU = 2,             /* jetty_id belongs to [1024, 1151] */
    JETTY_MODE_USER_CTL_NORMAL = 3, /* jetty_id belongs to [5312, 9407] */
    JETTY_MODE_CCU_TA_CACHE = 4,    /* jetty_id belongs to [1024, 1151] */
    JETTY_MODE_MAX
};

union JettyFlag {
    struct {
        uint32_t shareJfr : 1; /* 0: URMA_NO_SHARE_JFR, 1: URMA_SHARE_JFR */
        uint32_t reserved : 31;
    } bs;
    uint32_t value;
};

union JfsFlag {
    struct {
        uint32_t lockFree : 1;     /* default as 0, lock protected */
        uint32_t errorSuspend : 1; /* 0: error continue, 1: error suspend */
        uint32_t outorderComp : 1; /* 0: not support, 1: support out-of-order completion */
        uint32_t orderType : 8;    /* (0x0): default, (0x1): OT, (0x2): OI, (0x3): OL, (0x4): UNO */
        uint32_t multiPath : 1;    /* 1: multi-path, 0: single path, for ubagg only */
        uint32_t reserved : 20;
    } bs;
    uint32_t value;
};

struct JettyQueCfgEx {
    uint32_t buffSize;
    uint64_t buffVa;
};

union CstmJfsFlag {
    struct {
        uint32_t sqCstm : 1; /**< valid in jetty mode: JETTY_MODE_CCU */
        uint32_t dbCstm : 1;
        uint32_t dbCtlCstm : 1;
        uint32_t reserved : 29;
    } bs;
    uint32_t value;
};

/**
 * @ingroup libudma
 * jetty/qp create attr
 */
struct QpCreateAttr {
    void *scqHandle;
    void *rcqHandle;
    void *srqHandle;

    uint32_t sqDepth;
    uint32_t rqDepth;

    enum TransportModeT transportMode;

    union {
        struct {
            enum JettyMode mode;
            uint32_t jettyId;      /**< [optional] user specified jetty id, 0 means not specified */
            union JettyFlag flag;  /**< refer to union urma_jetty_flag */
            union JfsFlag jfsFlag; /**< refer to union urma_jfs_flag; jfs_cfg->flag */
            void *tokenIdHandle;   /**< NULL means unspecified */
            uint32_t tokenValue;   /**< refer to urma_token_t; jfr_cfg->token_value */
            uint8_t priority;      /**< the priority of JFS, range:[0-0xf] */
            uint8_t rnrRetry;      /**< the RNR retry count when receive RNR response, range:[0-7] */
            uint8_t errTimeout;    /**< the timeout to report error, range: [0-31] */
            union {
                struct {
                    struct JettyQueCfgEx sq; /**< required when cstmFlag.bs.sqCstm specified */
                    bool piType;             /**< false: op mode, true: async mode */
                    union CstmJfsFlag cstmFlag; /**< refer to union udma_jfs_flag */
                    uint32_t sqebbNum;          /**< required when cstmFlag.bs.sqCstm specified */
                } extMode;
                struct {
                    bool lockFlag;      /**< false: unlocked, true: locked by buffer, forced: true */
                    uint32_t sqeBufIdx; /* base sqe index */
                } taCacheMode;
            };
        } ub;
    };

    uint32_t resv[16U];
};

struct QpKey {
    // ROCE: qpn(4), psn(4), gid_idx(4), gid(16), tc(4), sl(4), retry_cnt(4), timeout(4) etc
    // UB: jetty_id(24), trans_mode(4)
    uint8_t value[HCCP_DEV_QP_KEY_SIZE];
    uint8_t size;
};

/**
 * @ingroup libudma
 * jetty/qp create info
 */
struct QpCreateInfo {
    struct QpKey key; /**< for modify qp or import & bind jetty */
    union {
        struct {
            uint32_t uasid;
            uint32_t id;        /**< jetty id */
            uint64_t sqBuffVa;  /**< valid in JETTY_MODE_CACHE_LOCK_DWQE and JETTY_MODE_USER_CTL_NORMAL */
            uint64_t wqebbSize; /**< valid in JETTY_MODE_CACHE_LOCK_DWQE and JETTY_MODE_USER_CTL_NORMAL */
            uint64_t dbAddr;
            uint32_t dbTokenId;
            uint32_t shareInfoLen;  /**< refer to struct ctx_qp_share_info */
            uint64_t shareInfoAddr; /**< refer to struct ctx_qp_share_info */
        } ub;
    };
    uint64_t va; /**< refer to struct urma_jetty *, struct ibv_qp * */
    uint32_t resv[16U];
};

enum JettyGrpPolicy {
    JETTY_GRP_POLICY_RR = 0,
    JETTY_GRP_POLICY_HASH_HINT = 1,
    JETTY_GRP_POLICY_MAX
};

enum TargetType {
    TARGET_TYPE_JFR = 0,
    TARGET_TYPE_JETTY = 1,
    TARGET_TYPE_JETTY_GROUP = 2,
    TARGET_TYPE_MAX
};

union ImportJettyFlag {
    struct {
        uint32_t tokenPolicy : 3;
        uint32_t orderType : 8;
        uint32_t shareTp : 1; /* 1: shared tp, 0: non-shared tp */
        uint32_t reserved : 20;
    } bs;
    uint32_t value;
};

enum JettyImportMode {
    JETTY_IMPORT_MODE_NORMAL = 0,
    JETTY_IMPORT_MODE_EXP = 1,
    JETTY_IMPORT_MODE_MAX
};

struct JettyImportExpCfg {
    uint64_t tpHandle;
    uint64_t peerTpHandle;
    uint64_t tag;
    uint32_t txPsn;
    uint32_t rxPsn;
    uint32_t rsv[16U];
};

struct QpImportAttr {
    struct QpKey key; /**< for RDMA, save key on rem_qp_handle for bind to modify qp */
    union {
        struct {
            enum JettyImportMode mode;
            uint32_t tokenValue;                   /**< refer to urma_token_t */
            enum JettyGrpPolicy policy;            /**< refer to urma_jetty_grp_policy_t */
            enum TargetType type;                  /**< refer to urma_target_type */
            union ImportJettyFlag flag;            /**< refer to urma_import_jetty_flag_t */
            struct JettyImportExpCfg expImportCfg; /**< only valid on mode JETTY_IMPORT_MODE_EXP */
            uint32_t tpType;                       /**< refer to urma_tp_type_t */
        } ub;
    };
    uint32_t resv[7U];
};

struct QpImportInfo {
    union {
        struct {
            uint64_t tjettyHandle; /**< refer to urma_target_jetty_t *tjetty */
            uint32_t tpn;          /**< refer to urma_tp_t tp */
        } ub;
    };
    uint32_t resv[8U];
};

/**
 * @ingroup libudma
 * jetty/qp import info
 */
struct QpImportInfoT {
    struct QpImportAttr in;
    struct QpImportInfo out;
};

union GetTpCfgFlag {
    struct {
        uint32_t ctp : 1;
        uint32_t rtp : 1;
        uint32_t utp : 1;
        uint32_t uboe : 1;
        uint32_t preDefined : 1;
        uint32_t dynamicDefined : 1;
        uint32_t udp : 5;
        uint32_t groupId : 15;
        uint32_t reserved : 6;
    } bs;
    uint32_t value;
};

/**
 * @ingroup libudma
 * get tp info list configuration
 */
struct GetTpCfg {
    union GetTpCfgFlag flag;
    enum TransportModeT transMode;
    union HccpEid localEid;
    union HccpEid peerEid;
};

/**
 * @ingroup libudma
 * tp info of a transport point
 */
struct HccpTpInfo {
    uint64_t tpHandle;
    uint32_t resv;
};
} // namespace openDCC
} // namespace ock

#endif // MF_GENETTY_HCCP_TYPES_H
