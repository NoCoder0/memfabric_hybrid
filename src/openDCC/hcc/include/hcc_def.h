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
#ifndef MF_OPENDCC_HCC_DEF_H
#define MF_OPENDCC_HCC_DEF_H

#include "genetty_def.h"

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *hcc_t;                                   /* stands for a Host Centric Communicator */
typedef void *hcc_server_t;                            /* stands for a host centric communicator with server/client */
typedef void *hcc_tunnel_t;                            /* one tunnel for data read/write/write_with_imm */
typedef genetty_memory_segment_t hcc_memory_segment_t; /* memory segment */
typedef hcc_memory_segment_t hcc_mem_segment_t;        /* memory segment, kept for compatibility */
typedef genetty_link_info_t hcc_link_info_t;           /* link info*/
typedef genetty_batch_op_options_t hcc_batch_op_options_t;
typedef genetty_batch_op_data_t hcc_batch_op_data_t;

typedef enum {
    TM_ONE_2_ONE = 0, /* one to one mode */
    TM_MANY_2_MANY,   /* many to many mode */
} hcc_mode_t;

typedef int32_t (*hcc_cq_callback)(genetty_cq_wc_t *wc, uint32_t wc_count);

typedef struct {
    hcc_mode_t mode;       /* mode one2one or many2many, default value: one2one */
    bool enable_profiling; /* enable profiling or not, default value: true */
    union {
        char *ip_mask;
        uint16_t device_index;
    } device_selection;              /* how to select device */
    uint16_t cq_count_per_device;    /* how many cq for one device, default value: 1 */
    hcc_cq_callback cq_callback;     /* callback if need, default value: null */
    uint32_t cq_depth;               /* depth of completion queue, default value: 10240 */
    bool cq_event_poll;              /* event poll or busy poll device, default value: true */
    bool post_wr_for_write_imm;      /* post wr for write_with_imm or not, default value: false */
    uint32_t tunnel_service_level;   /* service level of tunnel */
    uint32_t tunnel_sq_depth;        /* depth of send queue, default value: 1024 */
    uint32_t tunnel_rq_depth;        /* depth of receive queue, default value: 2048 */
    uint16_t tunnel_timeout_factor;  /* request timeout factor */
    uint16_t links_count_per_tunnel; /* links count per tunnel, default value: 1 */
    uint32_t flags;                  /* options flags, reserved for now, default value: 0 */
} hcc_options_t;

typedef struct {
    char ip[64];           /* listen ip address, null terminated, default value: empty */
    uint16_t port;         /* listen port, default value: 9011 */
    uint16_t end_port;     /* end port of auto find port, default value: 9111, valid only when auto_find_port is true */
    bool auto_find_port;   /* auto find port or not, default value: false, if true, port will be the start port */
    bool dont_listen;      /* don't listen, default value: false */
    hcc_options_t options; /* common options */
} hcc_server_options_t;

typedef struct {
    uint32_t sq_depth;       /* send queue depth, default value: 1024 */
    uint32_t rq_depth;       /* receive queue depth, default value: 2048 */
    uint16_t timeout_factor; /* request timeout factor */
    uint32_t flags;          /* options flags, reserved for now, default value: 0 */
} hcc_tunnel_options_t;

typedef struct {
    char *data;      /* serialized tunnel info, owned by this struct */
    uint32_t length; /* length of the serialized data in bytes */
} hcc_tunnel_info_t;

#define HCC_DEVICE_ERROR GEN_DEVICE_ERROR

#define HCC_OK              (0)
#define HCC_ERROR           (-1)
#define HCC_INVALID_PARAM   (-1100)
#define HCC_NOT_INITIALIZED (-1101)
#define HCC_MALLOC_FAILED   (-1102)
#define HCC_NOT_FOUND       (-1103)
#define HCC_POST_FAILED     (-1104)
#define HCC_START_FAILED    (-1105)
#define HCC_CONNECT_FAILED  (-1106)

#ifdef __cplusplus
}
#endif

#endif // MF_OPENDCC_HCC_DEF_H
