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

#include "dcc_profile.h"

#include "dcc_prof_profiler.h"

int dcc_prof_enabled = 0;
uint64_t dcc_arm_cpu_freq = 1;

#if defined(__aarch64__)
namespace {
struct ArmCpuFreqInitializer {
    ArmCpuFreqInitializer() noexcept
    {
        uint64_t freq = 0;
        __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
        freq /= 1000000UL; /* Hz -> MHz, so ticks / MHz is micro seconds */
        dcc_arm_cpu_freq = (freq == 0) ? 1 : freq;
    }
};
const ArmCpuFreqInitializer g_armCpuFreqInitializer;
} // namespace
#endif

extern "C" {
int32_t dcc_prof_init(dcc_prof_options_t *options)
{
    return ock::openDCC::profiling::Profiler::Instance().Init(options);
}

int dcc_prof_record(uint32_t pointId, const char *name, uint64_t timestamp, bool good)
{
    if (dcc_prof_enabled == 0) {
        return 0;
    }

    return ock::openDCC::profiling::Profiler::Instance().Record(pointId, name, timestamp, good);
}

void dcc_prof_uninit(void)
{
    ock::openDCC::profiling::Profiler::Instance().UnInit();
}
}
