# OFFLOAD 拷贝集成测试

## 目录职责

- `config.py` 校验容量、设备和超时。
- `conftest.py` 解析命令行参数，只在 OFFLOAD 用例执行时选择设备，并维护全运行失败状态。
- `offload_runtime.py` 管理延迟启动的双 worker OFFLOAD 池。切换池类型前释放上一组 worker，运行结束或首次失败时释放当前 worker。
- [`../ascend_devices.py`](../ascend_devices.py) 负责设备映射和选卡，所有用例共用。
- `sparse_copy/`每个文件一个 pytest class。class 实现 `setup(ctx)`、`run(ctx)` 和 `teardown(ctx)`。

## 运行

在 Linux Ascend 环境中，从仓库根目录运行。环境需要安装当前源码、CANN、torch、torch_npu 和 pytest。
`--offload-devices` 的行为见[设备选择](../README.md#设备选择)。

```bash
pytest test/integration/offload -v -s
```

单独运行 LOCAL_MTE 稀疏拷贝用例：

```bash
pytest test/integration/offload/sparse_copy/test_sparse_copy_001.py -v -s
```

## 添加用例

在对应目录中新增测试文件，并在普通 pytest `Test...` class 中实现 `setup(ctx)`、`run(ctx)` 和 `teardown(ctx)`。
每个 class 的 setup、run 和 teardown 会在各自 worker 中执行。
