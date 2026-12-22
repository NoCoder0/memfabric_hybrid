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
 * @file dcc_profile.h
 * @brief Public profiling interface of openDCC.
 *
 * The fast path records trace points into thread local counters without any lock. All thread local counters are
 * combined when the data is queried through the optional REST viewer.
 */

#ifndef MF_DCC_PROFILE_H
#define MF_DCC_PROFILE_H

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

extern int dcc_prof_enabled;      /* global profiling switch */
extern uint64_t dcc_arm_cpu_freq; /* arm cpu frequency used by the profiler */

/* Default listen port of the REST viewer. */
#define DCC_PROF_REST_VIEWER_PORT 19527

typedef struct {
    int16_t enabled;            /* profiling enabled or not */
    int16_t enable_p99;         /* collect p99 latency or not */
    int16_t enable_rest_viewer; /* enable the REST viewer or not */
} dcc_prof_options_t;

/*
 * Initialize the profiler. A repeated call while the profiler is already running is ignored.
 * Returns 0 on success, or a negative value when options is null.
 */
int32_t dcc_prof_init(dcc_prof_options_t *options);

/*
 * Record one trace point.
 * pointId:   trace point id, see dcc_profile_tid.h
 * name:      string literal which must outlive the profiler
 * timestamp: duration measured by the caller in microseconds
 * good:      true for a successful operation, false for a failure
 * Returns 0 on success, or a negative value when pointId is out of range.
 */
int dcc_prof_record(uint32_t pointId, const char *name, uint64_t timestamp, bool good);

/* Stop the profiler and the REST viewer, the recorded data is kept for the process lifetime. */
void dcc_prof_uninit(void);

/* Monotonic timestamp in microseconds, it is used by the DCC_PROF_* macros. */
static inline __attribute__((always_inline)) uint64_t dcc_timeus(void)
{
#if defined(__aarch64__)
    uint64_t ticks = 0;
    __asm__ volatile("mrs %0, cntvct_el0" : "=r"(ticks));
    return ticks / dcc_arm_cpu_freq;
#else
    struct timespec tp = {0, 0};
    (void)clock_gettime(CLOCK_MONOTONIC, &tp);
    return (uint64_t)tp.tv_sec * 1000000ULL + (uint64_t)tp.tv_nsec / 1000ULL;
#endif
}

/* Start timing a code block, it must be paired with DCC_PROF_END() in the same scope. */
#define DCC_PROF_START(TP_ID)                 \
    uint64_t dccTpBegin##TP_ID = 0;           \
    do {                                      \
        if (dcc_prof_enabled == 1) {          \
            dccTpBegin##TP_ID = dcc_timeus(); \
        }                                     \
    } while (0)

/* Record the duration started by DCC_PROF_START(). */
#define DCC_PROF_END(TP_ID, GOOD)                                                         \
    do {                                                                                  \
        if (dcc_prof_enabled == 1) {                                                      \
            (void)dcc_prof_record(TP_ID, #TP_ID, dcc_timeus() - dccTpBegin##TP_ID, GOOD); \
        }                                                                                 \
    } while (0)

/* Record a value measured by the caller. */
#define DCC_PROF_RECORD(TP_ID, VALUE, GOOD)                    \
    do {                                                       \
        if (dcc_prof_enabled == 1) {                           \
            (void)dcc_prof_record(TP_ID, #TP_ID, VALUE, GOOD); \
        }                                                      \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif //MF_DCC_PROFILE_H
