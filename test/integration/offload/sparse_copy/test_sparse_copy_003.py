#!/usr/bin/env python
# Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
# MemFabric_Hybrid is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of the Mulan PSL v2 at:
#          http://license.coscl.org.cn/MulanPSL2
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.

import torch
from memfabric_hybrid import offload
import torch.distributed as dist


class TestSparseCopy003:
    """
    单节点双进程，SHARED 场景将 host 侧 KV 通过 MTE 拷贝到 NPU
    目标预先填充为与源数据不同的值，拷贝后校验目标数据正确
    """

    K_DIM = 512
    V_DIM = 64
    ONE_GIB = 1 << 30
    DEFAULT_PORT = 23456

    def test_copy(self, shared_pool):
        shared_pool.run(type(self))

    def setup(self, ctx):
        ONE_GIB = self.ONE_GIB
        rank = ctx.rank

        self.pool = offload.Offload()
        config = offload.OffloadConfig()
        config.scene = offload.Scene.SHARED
        config.device_id = ctx.user_device_id
        config.reserve_size = ONE_GIB
        config.alloc_size = ONE_GIB if rank == 0 else 0
        config.world_size = 2
        config.rank_id = rank
        assert self.pool.initialize(config) == 0, f"rank_id:{rank} offload.initialize failed"

    def run(self, ctx):
        data = {
            'cpu': {'keys': [], 'values': [], 'key_ptrs': [], 'value_ptrs': []},
            'npu': {'keys': [], 'values': [], 'key_ptrs': [], 'value_ptrs': []},
            'len': {'keys': [], 'values': []},
        }
        elem_type = torch.bfloat16
        K_DIM = self.K_DIM
        V_DIM = self.V_DIM
        for _ in range(2048):
            if ctx.rank == 0:
                cpu_key = self.pool.empty([K_DIM, 1], dtype=elem_type).zero_()
                cpu_value = self.pool.empty([V_DIM, 1], dtype=elem_type).zero_()
            else:
                cpu_key = torch.ones([K_DIM, 1], dtype=elem_type)
                cpu_value = torch.ones([V_DIM, 1], dtype=elem_type)
            npu_key = torch.ones(K_DIM, dtype=elem_type).npu()
            npu_value = torch.ones(V_DIM, dtype=elem_type).npu()

            data['cpu']['keys'].append(cpu_key)
            data['cpu']['values'].append(cpu_value)
            data['cpu']['key_ptrs'].append(cpu_key.data_ptr())
            data['cpu']['value_ptrs'].append(cpu_value.data_ptr())

            data['npu']['keys'].append(npu_key)
            data['npu']['values'].append(npu_value)
            data['npu']['key_ptrs'].append(npu_key.data_ptr())
            data['npu']['value_ptrs'].append(npu_value.data_ptr())

            data['len']['keys'].append(cpu_key.numel() * elem_type.itemsize)
            data['len']['values'].append(cpu_value.numel() * elem_type.itemsize)
        size = len(data['cpu']['key_ptrs'] + data['cpu']['value_ptrs'])
        src_ptrs = torch.tensor(data['cpu']['key_ptrs'] + data['cpu']['value_ptrs'], dtype=torch.int64).npu()
        dst_ptrs = torch.tensor(data['npu']['key_ptrs'] + data['npu']['value_ptrs'], dtype=torch.int64).npu()
        len_ptrs = torch.tensor(data['len']['keys'] + data['len']['values'], dtype=torch.int32).npu()
        size_ptr = torch.tensor(size, dtype=torch.int32).npu()
        device = data['npu']['keys'][0].device

        dist.init_process_group("hccl", init_method=f'tcp://127.0.0.1:{self.DEFAULT_PORT}', rank=ctx.rank, world_size=2)
        dist.broadcast(src_ptrs, src=0)

        if ctx.chip == 'A2':
            hva = src_ptrs[0].item()
            dva = self.pool.get_dva(hva)
            if dva != hva:
                src_ptrs.add_(dva - hva)

        ctx.step("sparse_copy SHARED_MTE")
        ret = self.pool.sparse_copy(src_ptrs, dst_ptrs, len_ptrs, size_ptr, device)
        assert ret == 0, f"sparse_copy failed, ret={ret}"
        ctx.npu.synchronize()

        dst_tensors = data['npu']['keys'] + data['npu']['values']
        for dst_tensor in dst_tensors:
            dst_sum = dst_tensor.sum().item()
            assert dst_sum == 0, f"rank_id:{ctx.rank} dst tensor values not correct: {dst_tensor}"

    def teardown(self, ctx):
        self.pool.uninitialize()
