# Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
# MemFabric_Hybrid is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#          http://license.coscl.org.cn/MulanPSL2
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.

"""Check host-only BM rank layouts without loading the native runtime."""

import runpy
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

MODULE = (
    Path(__file__).resolve().parents[2] / "src/smem/python/memfabric_hybrid/memfabric_hybrid/benchmark/common/params.py"
)
resolve_rank_plan = runpy.run_path(str(MODULE))["_resolve_rank_plan"]


class TestHostRdma(unittest.TestCase):
    @patch.dict(sys.modules, torch=SimpleNamespace())
    def test_host_only(self):
        args = SimpleNamespace(protocol="host_rdma", device=None, direction=None)
        for cross, expected in [(False, 2), (True, 1)]:
            indices, devices, local, phases = resolve_rank_plan(args, [0], "bm", False, cross)
            self.assertEqual((indices, devices, local), ((), (), expected))
            self.assertEqual([p.name for p in phases], ["H2rH", "rH2H"])
        args.direction = "D2rH"
        with self.assertRaisesRegex(ValueError, "unknown direction"):
            resolve_rank_plan(args, [0], "bm", False, False)

    @patch.dict(sys.modules, torch=SimpleNamespace(npu=SimpleNamespace(is_available=lambda: True)))
    def test_npu_keeps_device_directions(self):
        args = SimpleNamespace(protocol="host_rdma", device=None, direction=None)
        _, devices, _, phases = resolve_rank_plan(args, [0, 1], "bm", False, False)
        self.assertEqual(devices, [0, 1])
        self.assertEqual([p.name for p in phases], ["D2rH", "H2rH", "rH2D", "rH2H"])
