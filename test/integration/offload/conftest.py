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

import logging
import os
import sys
from dataclasses import dataclass
from pathlib import Path

import pytest

os.environ.setdefault("PYTORCH_NPU_ALLOC_CONF", "expandable_segments:True")

from .config import (
    CHIP_PROTOCOL,
    COMMON,
    PROTOCOL_DATA_OP_TYPE,
    skip_reason,
    validate_config,
)
from ascend_devices import detect_chip, select_devices

LOG = logging.getLogger(__name__)
_OFFLOAD_RUN = pytest.StashKey["OffloadRun"]()
_OFFLOAD_ROOT = Path(__file__).parent.resolve()


@dataclass
class OffloadRun:
    config: pytest.Config
    pool: object | None = None
    failure_nodeid: str | None = None
    failure_reason: str | None = None
    close_started: bool = False

    def failed(self):
        return self.failure_nodeid is not None

    def record_failure(self, nodeid, reason):
        if self.failed():
            return
        self.failure_nodeid = nodeid
        self.failure_reason = " ".join(str(reason).splitlines())[:2000]
        cleanup_error = self.close_pool()
        if cleanup_error is not None:
            self.failure_reason = f"{self.failure_reason}; pool cleanup: {cleanup_error}"

    def close_pool(self):
        if self.pool is None or self.close_started:
            return None
        self.close_started = True
        try:
            self.pool.close()
        except Exception as exc:
            LOG.exception("OFFLOAD pool cleanup failed")
            return exc
        return None


def pytest_addoption(parser):
    group = parser.getgroup("offload")
    group.addoption("--offload-chip", default=None, choices=["A2", "A3", "A5"])
    group.addoption("--offload-protocol", default=None, choices=tuple(PROTOCOL_DATA_OP_TYPE))
    group.addoption(
        "--offload-devices",
        nargs=2,
        type=int,
        default=None,
        metavar=("RANK0", "RANK1"),
        help="Indices into ASCEND_RT_VISIBLE_DEVICES, or Ascend logical device IDs when unset",
    )
    group.addoption("--offload-setup-timeout", type=float, default=COMMON["setup_timeout"])
    group.addoption("--offload-case-timeout", type=float, default=COMMON["case_timeout"])
    group.addoption("--offload-cleanup-timeout", type=float, default=COMMON["cleanup_timeout"])


def _config(config, devices, chip=None):
    selected = dict(COMMON)
    selected.update(
        {
            "devices": list(devices),
            "setup_timeout": config.getoption("--offload-setup-timeout"),
            "case_timeout": config.getoption("--offload-case-timeout"),
            "cleanup_timeout": config.getoption("--offload-cleanup-timeout"),
        }
    )
    selected["protocol"] = config.getoption("--offload-protocol") or CHIP_PROTOCOL.get(chip, "")
    return selected


def pytest_configure(config):
    # Only static command-line parameters are checked here. collect-only must not load ACL or inspect devices.
    workers = config.getoption("numprocesses", default=0)
    if workers not in (None, 0, "0"):
        raise pytest.UsageError("OFFLOAD tests require one pytest process; do not use pytest-xdist -n")
    try:
        validate_config(_config(config, config.getoption("--offload-devices") or COMMON["devices"]))
    except ValueError as exc:
        raise pytest.UsageError(str(exc)) from exc
    config.stash[_OFFLOAD_RUN] = OffloadRun(config)


def _is_offload_item(item):
    try:
        item.path.resolve().relative_to(_OFFLOAD_ROOT)
    except ValueError:
        return False
    return True


def _skip_after_failure(item):
    state = item.config.stash[_OFFLOAD_RUN]
    if state.failed():
        pytest.skip(f"OFFLOAD run stopped after {state.failure_nodeid}: {state.failure_reason}")


@pytest.hookimpl(tryfirst=True)
def pytest_runtest_setup(item):
    if _is_offload_item(item):
        _skip_after_failure(item)


@pytest.hookimpl(wrapper=True)
def pytest_runtest_teardown(item, nextitem):
    result = yield
    if nextitem is not None and _is_offload_item(item) and not _is_offload_item(nextitem):
        last_bm_item = next(candidate for candidate in reversed(item.session.items) if _is_offload_item(candidate))
        if item is last_bm_item:
            cleanup_error = item.config.stash[_OFFLOAD_RUN].close_pool()
            if cleanup_error is not None:
                raise cleanup_error
    return result


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_makereport(item, call):
    outcome = yield
    report = outcome.get_result()
    if _is_offload_item(item) and report.failed:
        reason = str(call.excinfo.value) if call.excinfo is not None else report.longreprtext
        item.config.stash[_OFFLOAD_RUN].record_failure(item.nodeid, f"{report.when}: {reason}")


@pytest.fixture(scope="session")
def shared_pool(request):
    from .offload_runtime import Pool

    state = request.config.stash[_OFFLOAD_RUN]
    _skip_after_failure(request.node)
    if state.pool is None:
        chip = request.config.getoption("--offload-chip")
        if chip is None and sys.platform == "linux":
            chip = detect_chip()
            if chip is None:
                raise pytest.UsageError("Unable to auto-detect chip; pass --offload-chip explicitly")
        requested = request.config.getoption("--offload-devices")
        devices = requested or COMMON["devices"]
        if sys.platform == "linux":
            try:
                devices = select_devices(chip, requested=requested, count=2)
            except ValueError as exc:
                raise pytest.UsageError(str(exc)) from exc
            if devices is None:
                raise pytest.UsageError(
                    "Unable to select two healthy Ascend devices; pass --offload-devices explicitly"
                )
        LOG.info("OFFLOAD worker device IDs: %s", devices)
        selected = _config(request.config, devices, chip)
        reason = skip_reason(selected, chip)
        if reason:
            pytest.skip(reason)
        try:
            validate_config(selected)
        except ValueError as exc:
            raise pytest.UsageError(str(exc)) from exc
        state.pool = Pool(selected)
        state.pool.chip = chip
    try:
        yield state.pool
    finally:
        cleanup_error = state.close_pool()
        if cleanup_error is not None and not state.failed():
            raise cleanup_error
