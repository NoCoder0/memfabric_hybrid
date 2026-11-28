# openDCC R_npu_roce 接入与验收

本分支基于 MemFabric master `3b45c951c8efc380629353d6ac6ef0047126c2b1`，
导入 `host_raw_xdma` 的 openDCC 基础代码 `04c0605c7db4c8a68d0a44209b2c44ea6d435f28`。
MemCache 接口基线为 master `eab3f0d42e5cce8084337755ceea8f90998170fd`，不修改其公共接口。
交付分支为 `feat/kunpeng-dram-v4`，远端为 `NoCoder0/memfabric_hybrid`。

目标是 A3 业务 KV HBM 与鲲鹏 CX7 DRAM 缓存池之间的直接 RDMA WRITE/READ。
Host DRAM 是远端缓存的最终存放位置；A3 不分配本机 DRAM swap，不复制 KV 到本机临时区。
本次只验收 128K、256K 两个序列档位；代码与模拟测试通过不代表硬件、业务正确性或性能已经通过。

## 2026-11-28：移除 openDCC 的 HCOMM 依赖（仅代码修改，未测试）

当前实现删除了 openDCC 对 `libhcomm.so` 和定制 `HcommDeviceRdmaAcquire/Release` 的动态加载。
Rdev 直接通过 `libra.so` 的 HCCP/RA 接口创建或查询；AI QP、AICPU 提交、FENCE/Drain、
Notify/Event 完成确认和 HBM 直达流程保留。MF 启用 openDCC 时也跳过公共初始化中原有的
HCCL/HCOMM 预加载；同进程若另行使用旧 RDMA 后端，其 HCCL 兜底在实际需要时加载。
openDCC 关闭时沿用原初始化流程。模型自身使用 HCCL 所加载的库不属于 openDCC 的依赖。

资源所有权与 AICPU 数据路径分别配置，所有配置均须在进程初始化前设置，不支持热切换：

| 配置 | 行为与约束 |
| --- | --- |
| `MF_OPENDCC_DEVICE_AICPU=1`、`MF_OPENDCC_A3_SHARED_RDEV=0` | 独立 AICPU 路径：openDCC 自行打开 TSD、初始化 RA 并创建 Rdev，最后释放自己拥有的资源；仅用于没有其他组件管理同卡 RA/Rdev 的进程 |
| `MF_OPENDCC_A3_SHARED_RDEV=1` | 借用已有 RA Rdev，并启用 AICPU；此开关不再获取 HCOMM lease，也不再创建缺失的共享资源。外部所有者必须先创建 Rdev，并在 openDCC 全部请求、QP、MR 和通知资源清理完成后才能销毁 Rdev/RA/TSD |
| 两个开关都未设置或为 `0` | 保持既有 Host 提交/轮询路径；不作为 HCCL 共存方案 |

`MF_OPENDCC_A3_SHARED_RDEV=1` 优先保证使用 AICPU，即使 `MF_OPENDCC_DEVICE_AICPU=0` 也不会退回
Host CQ 轮询。独立运行时 A3 和 CX7 两端均设置 `MF_OPENDCC_DEVICE_AICPU=1`，保证 Host 导出
Drain 控制 MR；借用模式也可沿用旧的两端 `MF_OPENDCC_A3_SHARED_RDEV=1` 配置。

独立 AICPU 模式发现同卡已经有 Rdev 时拒绝重复初始化。借用模式找不到 Rdev 时直接报错，
不调用 HCCL 创建占位通信域，不回退为自建 Rdev。查询仅按物理卡返回缓存句柄，不提供资源引用；
创建 QP 后以实际 GID 核对期望 IPv4，地址不符时关闭本次 QP 并报错。
借用模式不调用 `RaRdevDeinit/RaDeinit/TsdClose`；自身资源清理失败时仍保留原来的待清理状态，
外部所有者也必须继续保留网络资源。独立模式按 QP/MR、Rdev、RA、TSD 的顺序释放。

本次不承诺任意初始化/销毁顺序的 HCCL 共存；独立模式运行期间不能另行启动同卡 HCCL 网络管理。
若需要 HCCL 先销毁后 openDCC 仍运行，须另行解决 RA/TSD 层的共同生命周期，不能以本地引用计数替代。
当前批容量 255、队列 256、READ 分组、peer 错峰开关和设备内核保持原样。

按用户要求，本次未编译、未运行 UT、未执行真机或性能测试。CANN 9.3 的实际接口导出、ABI、
独立初始化和上述受限共存流程均待验证；下文共享 Rdev 的历史验收来自定制 HCOMM 版本，
不能作为本次移除依赖后的验证结果。

## 1. 接口和职责

```text
MemCache（原有 register_buffer / batch set/get）
  -> SMEM BM / MemEntityDefault / HostComposeDataOp（复用）
  -> ComposeTransportManager（原有 DEVICE_RDMA 协议槽）
  -> OpenDccTransportManager（新增公共适配）
       DeviceRdmaOpenDccTransportManager（NPU 构建）
       HostRdmaOpenDccTransportManager（NONE 构建）
  -> DlOpenDccApi -> libmf_opendcc.so 的 hcc_* C 接口
  -> HCC communicator / MR / tunnel / request
  -> Genetty Device RDMA + HCCP / TS 或 Host verbs
```

MF 不直接依赖 Genetty 的 context/QP/MR 实现，只调用 HCC 导出的接口。
两端均使用原有 `device_rdma` 逻辑协议；本地 provider 分别是 `DEVICE_RDMA_GENETTY` 与 `HOST_RDMA_GENETTY`。
不新增 MF 协议枚举，不把鲲鹏侧改成另一套逻辑协议。

| MF 接口 | HCC 接口及约束 |
| --- | --- |
| `OpenDevice` / `CloseDevice` | `hcc_init/create` 与 `hcc_destroy/uninit`；按 MF 逻辑设备 ID 获取选定的 Device Context，不逐卡打开所有 NPU |
| `RegisterMemoryRegion` / `UnregisterMemoryRegion` | `hcc_memory_register/unregister`；支持建链后注册、同区间引用计数，存在请求引用时不能注销最后一个 MR |
| `QueryMemoryKey` / `UpdateMemoryKey` | HCC MR 编解码；MF 外层保存匹配用 GVA，内层保存实际网卡可访问地址和 key；更新 GVA 不改网络地址 |
| `Prepare` / `UpdateRankOptions` | 更新对应 rank 的地址、provider 和 MR 集合；实体信息更新不携带 key 时保留已有 MR |
| `ConnectRank` | `hcc_tunnel_create/export/import`；复用 acc_links TCP/TLS 控制面交换不透明链接信息 |
| `WriteRemote[BatchAsync]` / `ReadRemote[BatchAsync]` | 构造带真实地址、offset、size、lkey/rkey 的描述符，`hcc_tunnel_submit` → `hcc_request_wait` → `hcc_request_release` |
| `Synchronize` | 首版适配在每次调用内完成提交和等待；此处检查连接状态 |
| `RemoveRanks` | 销毁所选 peer 的 tunnel 并释放控制连接；重新加入必须重新交换 QP 和 key |

控制面由小 rank 发起，经历 EXPORT、IMPORT、READY。Device 端先 import 后导出最终属性，
Host 端导入对端最终属性后才进入 READY。双方完成后才允许业务访问。
控制消息使用非阻塞连接；无链接数据的消息带一个版本字节，满足 acc_links 的非空消息体约束。
RDMA TC 默认 132，可通过原有 `MF_DEVICE_RDMA_TC` 配置；保持与现有 A3 RoCE 配置一致。
若 A3 建链后 HCCP 返回的路径 MTU 为 0，可在 A3 进程设置 `MF_OPENDCC_DEVICE_PATH_MTU`。
取值为实测 QP 路径 MTU 的字节数（256、512、1024、2048 或 4096），且须在目标 Host 端口的 active MTU 范围内。
控制端点复用 MF 原有 `transUrl`，即 MC 的 `hcom_url`：从基础端口 + rank 至 65535 的范围内，
复用 `AccFindAvailableTcpPort` 选择可用端口，`GetNic()` 通过原有实体元数据发布实际端口。
同一进程不同 BM ID 可复用基础 URL，各自监听、握手和销毁，部署时需开放实际控制端口范围。

HCC 请求保存描述符和 MR 引用，每个 tunnel 接受一个活动 batch；同一 batch 逐 WR 推进，检查真正 RDMA CQE 的
状态、操作与 `usr_ctx` 后才推进下一条。超过 32 位长度的区间拆成多个 WR。
为保持首版最小实现，进度由 `hcc_request_wait` 调用线程驱动，不新增后台线程或每 block 线程，
原 `HccCqeHarvester` 占位类没有进入本路径。`submit` 接受请求不表示数据已完成，也不会独立在后台推进。

MF 中名称带 `Async` 的新适配接口仍等本 rank 的请求完成后才返回，保持旧数据算子的失败出口安全。
投递失败、CQ 错误或超时必须先停止 QP 的 DMA 访问，再允许业务复用缓冲区；不能确认停止时终止该测试实例。
错误码在适配层转换，不把 HCC 错误码直接当成 MF 错误码；失败后不自动换回旧后端或重放 WRITE。
控制连接断开或数据请求失败后，SMEM 链接查询返回 IDLE；显式重新连接会销毁旧 QP、重新握手。
注销 MR 失败会保留 SMEM 注册记录、HYBM slice 与 VA 映射，调用方重试成功后才释放这些记录。

HCC 原先未实现的 P2P `destroy/unregister/tunnel_destroy/tunnel_import` 改为返回状态，options 增加 provider 等字段。
旧二进制消费者需重新编译；MF/SMEM/MemCache 公共 ABI 不变。此次实现只覆盖 P2P，不宣称原有 HCC server/client 占位接口可用。

## 2. 修改边界

新增代码集中在 openDCC、两个派生 manager、公共 manager、动态加载器、测试与独立启动/验证工具。
原有代码的必要接点：构建开关、Compose 后端选择、Entity 加载与逻辑设备传入、NONE 的 SMEM 普通 BM 入口、
Host 数据算子选择，以及 Host DRAM 映射跳过 NPU HAL 注册。

`BUILD_OPENDCC` 默认 OFF；运行时 `MF_HYBM_RDMA_USE_OPENDCC` 默认 0，开关未启用时原后端选择保持原行为。
启用后仅普通 BM、纯 DEVICE_RDMA、Host 发起、DEFAULT 角色的实体选择 openDCC。
同一进程内 TRANS、provider/代理、mixed protocol 和 AI Core 发起实体仍使用原有后端。
已选择 openDCC 的实体遇到缺少构建或加载失败时明确报错，不回退旧后端。环境选择按进程启动配置生效，不支持热切换。

### 固定回放的 peer 错峰访问实验开关

`MF_REPLAY_PEER_ORDER_MARKER` 默认为未设置。显式启用 openDCC、方向为
`HYBM_GLOBAL_HOST_TO_LOCAL_DEVICE`，且该变量指定的 marker 文件存在时，Compose 按
`(local_rank + 4 * thread_lane) % 16` 选择循环访问起点。线程首次参与时取得 lane，之后保持不变；
各 peer 内的描述符顺序、地址、长度、标志及底层完成/FENCE 流程保持原样。
未设置变量、文件不存在、openDCC 关闭或其他传输方向时，沿用原遍历顺序。

这是已测固定回放算法的显式实验入口，适用源 peer 编号 0～15、每进程四条读取线程、
目标片段互不重叠的用例，不是通用拓扑调度策略。变量须在进程启动前设置；
同一实例的开/关对照通过创建或移除 marker 文件完成，只能在全部请求排空的阶段边界切换。
该提交不修改现有批容量255、队列256，也不新增内核或改变传输资源生命周期。

既有真机数据是在批511/队列512、16个loader、固定源分布及每轮95,926,026,240bytes条件下取得：
原顺序→循环顺序→原顺序为224.03→244.18→224.26GB/s；持续段原顺序225.14、循环顺序244.23GB/s。
这支持该固定回放下约8.5%～8.9%的完整加载收益，尚未证明当前255/256配置或模型prefill有相同收益。
硬件CQE计数缺口仍单列，不能宣称全部硬件验证通过。

回归用例 `HybmPeerOrderCpuTest.DescriptorContract` 直接注入录制算子，核对开/关/开关恢复、
原始描述符与控制字段、WRITE顺序和错误短路；在 `MF_HYBM_RDMA_USE_OPENDCC=0/1` 两个独立进程各通过一项。
本次入库复用与上述实测候选完全一致的实现和已通过用例；原始证据位于
`output/opendcc-independent-loading-20261124/peer-order-checkpoint-20261124/`。

## 3. 构建与测试

分别在目标平台构建，保留旧产物，使用独立安装前缀或容器：

```bash
# A3
bash script/build_and_pack_run.sh --xpu_type NPU --build_opendcc ON
# 鲲鹏：使用 libibverbs 和 CX7 驱动，不依赖 ACL 设备初始化
bash script/build_and_pack_run.sh --xpu_type NONE --build_opendcc ON
```

新增库为 `output/openDCC/lib64/libmf_opendcc.so`，公共头文件在 `output/openDCC/include`，
样例在 `output/openDCC/bin/hcc_pingpong`。ON 构建的 run 包与 Python wheel 均携带此库。
新 manager 用 dlopen 加载 HCC；从源码目录手工部署时，把 MF、SMEM、openDCC 库放入同一独立运行目录并设置库搜索路径。
Bazel 暂不支持该可选后端，wrapper 对 ON+Bazel 报错，默认 Bazel 流程保持原行为。

```bash
git submodule update --init --recursive
bash script/run_opendcc_ut.sh
MF_HYBM_RDMA_USE_OPENDCC=1 bash script/run_opendcc_ut.sh 'OpenDccSelectionTest.*:HccP2pTest.*'
python3 examples/opendcc/test_verify.py
```

测试覆盖 Genetty 原有用例、HCC 建链后注册/偏移读写/保护区/多 peer/部分失败/超时/MR 引用，
以及三个 MF manager 通过实际 TCP 控制连接握手、交换变长 key 和偏移 WRITE/READ。
这些 UT 的 RDMA/ACL/HCCP 是模拟接口，不能替代真机数据验证。

先在两台机器运行只经公开 HCC 通信接口的样例：

```bash
# 鲲鹏：分别指定控制网 IP 和 CX7 RoCE IP
LD_LIBRARY_PATH=/opt/opendcc/lib:$LD_LIBRARY_PATH hcc_pingpong host <control-ip> 21000 <cx7-roce-ip>
# A3：最后一个参数是 ACL UserDeviceId，程序转换为 LogicDeviceId
LD_LIBRARY_PATH=/opt/opendcc/lib:$LD_LIBRARY_PATH hcc_pingpong device <host-control-ip> 21000 0
# 可追加第二个 Host 服务端，复用同一 communicator，验证不同数据图案
hcc_pingpong device <host1> 21000 0 <host2> 21000
```

样例在建立 tunnel 后才注册 HBM/DRAM，执行两段 WRITE、两段 READ，验证数据、偏移及两侧保护区。
样例中的 HBM 初始化和结果校验使用 ACL 拷贝；实际网络传输的 SGE 始终指向 HBM。

## 4. MemCache/vLLM 新组启动

MC 保持现有普通 BM 接入，两端协议使用 `device_rdma`；不要使用历史 provider/代理配置。
复用既有模型、KV 池、数据和请求发生器，独立生成启动命令，不能先运行旧 `roce_v3.start` 再覆盖冻结库。
如果缓存池仅需 A3 与 CX7 之间的数据链路，在全部数据 rank 上配置 `MF_OPENDCC_HETEROGENEOUS_ONLY=1`，
并省略 `tag_op_info`。同类 peer 保留 BM 元数据交换，只在异构 peer 之间建立数据 QP。

vLLM connector 原 `_register_buffers_if_needed()` 忽略注册返回值，新路径必须先补检查：

```bash
# 在实际运行镜像对应的 vllm-ascend 源码根目录执行
git apply --check /path/to/memfabric_hybrid/examples/opendcc/vllm_ascend_register_buffer.patch
git apply /path/to/memfabric_hybrid/examples/opendcc/vllm_ascend_register_buffer.patch
```

补丁只在 openDCC 开关为 1 时启用严格注册：失败会清理本批已注册区间并抛错，成功记录 worker PID、device 和 KV 区间。
补丁按当前本地 vllm-ascend 接口制作，部署前必须在实际 GLM5.2 0.30 镜像代码上通过 apply 检查并打包部署；
仅放补丁到仓库不会修改已有镜像。默认模式保持原有注册处理行为。

```bash
# <command> 是该节点独立生成的 MC/vLLM 启动命令；wrapper 不覆盖模型或协议参数
bash examples/opendcc/start.sh /opt/opendcc/lib device <command> <args...>
MF_OPENDCC_RDMA_IP=<cx7-ip> bash examples/opendcc/start.sh /opt/opendcc/lib host <command> <args...>
```

wrapper 强制设置 `MF_HYBM_RDMA_USE_OPENDCC=1`、`MF_HYBM_RDMA_USE_HCOMM=0`、
`MF_HYBM_RDMA_FORCE_UNREGISTERED=0`、`MF_HYBM_RDMA_SWAP_SPACE_SIZE=0`。
检查真实进程加载映射，防止 Python 包的绝对路径加载覆盖库搜索路径。
保留模型集合通信/Mooncake 所需依赖；出现 HCCL 等库不等于业务 RDMA 后端选择错误。

## 5. 路径证据与性能判定

功能取证时打开 MF DEBUG 日志，执行真实 KV 远端写入和回温，然后在服务运行期间执行 `verify.py`。
manifest 必须列出全部 P worker 和 Host 服务，PID 使用执行 verifier 所在 PID namespace 的值，日志必须包含原生 PID 前缀。
每个进程指定 rank、role、日志，以及期望的 MC/MF/openDCC 文件 SHA-256，例如：

```json
{
  "hosts": [
    {"pid": 2345, "rank": 16, "log": "/logs/host-16.log"},
    {"pid": 2346, "rank": 17, "log": "/logs/host-17.log"}
  ],
  "processes": [
    {
      "pid": 1234, "rank": 0, "role": "device", "peers": [16, 17], "log": "/logs/p-worker.log",
      "libraries": {
        "libmf_smem.so": "实际SHA256", "libmf_hybm_core.so": "实际SHA256",
        "libmf_opendcc.so": "实际SHA256", "libmemcache.so": "实际库名及SHA256"
      }
    },
    {
      "pid": 2345, "rank": 16, "role": "host", "log": "/logs/host.log",
      "libraries": {
        "libmf_smem.so": "实际SHA256", "libmf_hybm_core.so": "实际SHA256",
        "libmf_opendcc.so": "实际SHA256", "libmemcache.so": "实际库名及SHA256"
      }
    }
  ]
}
```

```bash
python3 examples/opendcc/verify.py runtime.json --output runtime-evidence.json
```

跨节点分别在对应节点运行，`processes` 包含该节点全部相关进程，汇总所有节点报告。
在 Device 节点汇集目标 Host 日志，`hosts` 记录日志中的原始 Host PID、rank 和本地归档路径；
Host 节点自己的 `processes` 报告仍负责验证其实际加载库和运行环境。
脚本读取 `/proc/PID/maps` 的实际库并校验哈希，检查 provider/env，关联 connector KV 区间和 HBM MR。
每个 `peers` 目标 Host 都必须有完成的 READ 和 WRITE，远端 DMA 地址须落在该 Host 的 DRAM MR 内；
访问另一个 NPU 的 READ 不能作为 Host 回温证据。
它验证记录到的 DMA 地址路径，不替代业务输出正确性、双侧网口计数或完整进程清单核对。
取证结束后正式性能测试关闭逐描述符 DEBUG 日志，避免日志 I/O 影响结果；保存取证和正式测试各自的完整配置。

128K 使用 131072 输入、256 输出；P max-num-seqs=1、DP2 TP8 DCP1，按冻结 manifest 跑一次 C8 预热、
C16 对照及 C2/C4/C8/C12/C16 正式阶段。256K 使用 262144 输入、256 输出、DP2 TP8 DCP8，
原 C4 对照和 headroom 扫描分别按各自 manifest 的上下文上限、并发、水位运行，不混用配置或输入。
不增加其他序列长度档位。

原后端与 openDCC 使用相同硬件、模型、MC/MF 基线、冻结输入与测量窗口；保留后端所需配置差异。
将既有采样结果汇总为两个 JSON，顶层包含相同 `comparison_config`、各自 `artifacts` 哈希、`evidence` 路径和 `stages`。
每个 stage 至少包含：

```json
{
  "input_tokens": 131072, "stage": "formal_c16_control", "round": 1,
  "dataset_sha256": "实际SHA256", "requests": 160, "succeeded": 160,
  "output_tokens": 256, "concurrency": 16, "warmup": "一次C8/80条", "max_model_len": 262144,
  "data_correct": true, "hbm_direct": true, "swap_bytes": 0,
  "requests_per_second": 1.0, "output_tokens_per_second": 256.0,
  "ttft_mean_ms": 1000.0, "ttft_p50_ms": 900.0, "ttft_p95_ms": 1500.0,
  "tpot_ms": 10.0, "duration_seconds": 160.0
}
```

以上数字仅说明字段，不是实测结果。必须从原始日志/请求结果填入真实数据，归档命中率、实际计算 token、失败数、
CPU、队列等待和 A3/CX7 双侧计数；完整阶段清单按冻结计划核对。

```bash
python3 examples/opendcc/compare.py baseline.json opendcc.json --output comparison.json
```

脚本默认要求同时提供 128K、256K。仅验收 128K 时追加 `--128k-only`。
两种模式均逐阶段/逐轮配对，不设回退容忍百分比；吞吐不降低，TTFT/TPOT/窗口耗时不增加。
有波动时保留所有成对测量，不能取最好一轮。单 WR 窗口或逐 rank 完成若形成瓶颈，需依据真机结果优化后重测；
本次不预先承诺该功能版本的吞吐达到旧后端。

回滚时停止新组，恢复旧产物、配置及运行开关后冷启动。不要热切换已创建的 QP/MR。

## 6. 本地验证记录（2026-11-21）

环境为 WSL Ubuntu 22.04、x86_64、GCC 11.4。通过 CMake 直接构建，关闭 Python/HCOM；
NPU 配置仅验证该条件编译分支，不代表已在 AArch64、CANN 或 A3 上运行。

| 检查 | 结果 |
| --- | --- |
| `XPU_TYPE=NONE, BUILD_OPENDCC=ON` DEBUG / RELEASE | 构建通过，包含 HCC 样例；RELEASE 启用仓库的 Werror |
| `XPU_TYPE=NPU, BUILD_OPENDCC=ON` DEBUG | 构建通过 |
| `XPU_TYPE=NONE, BUILD_OPENDCC=OFF` DEBUG | 构建通过；hybm 动态库无新增 manager 符号 |
| openDCC UT | 149 项通过，含真实 TCP 控制连接与模拟 RDMA 数据路径 |
| 独立进程设置 `MF_HYBM_RDMA_USE_OPENDCC=1` | 后端选择用例通过 |
| 原 MF 相关回归（开关关闭） | 432 项中 427 项通过、5 项失败；对应 master 原版实现也复现同样 5 项失败，见下文 |
| clang-format 18.1.8 / Ruff 0.14.14 | 新增/修改代码检查通过，原 MF 文件仅格式化修改区间 |
| 启动及验收工具 | Shell 语法、环境覆盖、伪 `/proc` 取证、配对指标及回退拒绝用例通过 |
| vLLM connector 补丁 | 本地 vllm-ascend 源码 `git apply --check` 通过；注册成功/失败回滚分支模拟通过 |

原 MF 回归包含 ComposeTransportManager、HybmComposeDataOp、Entity、ConnBasedSegment、SMEM BM。
失败项及本地原因：

- `HybmEntityDefaultTest.SetExtraContext_Success_ReturnOk`：NONE 后端与测试中的 Ascend Memcpy mock 不匹配。
- `HybmConnBasedSegmentTest.AllocLocalMemory_MapsOneSliceAndTracksVa`、`Export_AfterRereserveUsesCurrentSlice`、
  `FreeMemory_ReleasesSlicesAndReservedWindow`：WSL 环境大页分配/映射失败。
- `HybmConnBasedSegmentTest.ReleaseRegisteredHostMemory_UnregistersDeviceForProviderAndProxy`：
  NONE 构建不执行测试所期望的 Ascend HAL 注册。

对照时从 master `3b45c951` 提取原版 `hybm_entity_default.cpp`、`hybm_conn_based_segment.cpp`，
使用相同编译配置重新编译、替换对应对象后单独运行这五项，均复现失败；未修改原有测试或业务代码来绕过它们。
这不是完整主干 UT 通过证明，也未执行全仓 ASAN/覆盖率验收。

尚未执行目标 A3/CX7 双机样例、GLM 0.30 镜像部署、128K/256K 业务及性能对照。
run 包和 wheel 的复制路径已接入，完整打包安装尚未在目标环境验证。
connector 补丁必须先对实际部署镜像内源码校验再应用。

## 7. 审阅修复与 CANN 共存限制

HCCP 结构按本地 hcomm `dd21371a3` 的 `hccp_common.h` 对齐：`QpAttr` 为 112 字节，
`vendorPrivInfo` 偏移 40，64 字节 `feature` 偏移 48；`TypicalQp` 为 184 字节。
代码增加大小/偏移静态断言，mock 按实际 CANN 写入完整尾部并检查相邻内存。
Host 显式 IP 选择匹配的 RoCE v2 GID，QP 导出和 RTR 使用同一个 GID/index；
同一网口不同 IP/VLAN 的 context 不修改彼此已选定的 GID。

**HCCL 先初始化同卡资源的共存路径尚未完成，不能据此宣称 GLM Worker 已可用。**
当前 Device Context 仍自行初始化 RA/TSD/Rdev。检查目标 CANN 源码发现：

- `RaRdevGetHandle` 可查询已存在 Rdev，但没有公开资源引用计数语义。
- `RaQpCreateWithAttrs` 会清零 `dataPlaneFlag`，仅设置 `cq_cstm` 不能让当前 OP_EXT QP 脱离后台 CQ 轮询。
- HCCL 的 lite 后台线程与 `RaPollCq` 会消费同一个 CQ；直接借用已有 Rdev 不能保证本库收到每个 CQE。
- 在借用 RA 后另建 Rdev 会改写设备级 notify 地址/cache，也不能作为不影响 HCCL 的替代实现。

如果保留当前 Host 手动轮询 CQ 的方案，需要目标 CANN 提供受支持的、按 QP 排除后台轮询的接口，
以及清晰的资源借用生命周期。参考 hcomm 的设备侧提交与通知机制是另一候选方向，见第 8 节。
2026-11-21 已确认本轮保留此限制，作为后续待解决问题记录，不增加 CANN/HCCP 接口或补丁。
本分支未使用私有结构强转或关闭 HCCL 全局线程来绕过。
独立 openDCC 模拟测试不证明 HCCL 共存，也不证明 128K/256K 业务与性能通过。

后续解决条件：明确借用 RA/TSD/Rdev 的所有权与释放规则，保证每个 QP 的 CQE 只有一个消费方；
分别验证独立初始化和 HCCL 先初始化两种顺序，并确认 openDCC 销毁后 HCCL 集合通信仍正常。
该限制解除并完成真机验证前，GLM Worker 的 HCCL 共存路径保持未验收状态。

本轮修复验证（同一 WSL/NONE 环境）：

- openDCC 开关开启：156 项全部通过；关闭：153 项通过、3 项按条件跳过。
- 原 MF 与 acc_links 回归：490 项中 485 项通过，失败仍为第 6 节列出的同 5 项。
- 开关开启的 Compose/数据算子/TRANS 元数据及回调单测：154 项全部通过。
- 验收脚本：5 项通过，包含 NPU READ 不能替代目标 Host READ、逐 Host 双向操作和远端 MR 范围检查。
- NONE RELEASE、NPU DEBUG、NONE 关闭 BUILD_OPENDCC 构建通过；关闭构建的 hybm 动态库无 OpenDccTransportManager 符号。
- 完整 TRANS 测试中的真实 HOST_TCP 收发因本地未构建/安装 `libhcom.so` 无法完成；
  开关关闭后单独运行同样复现缺库，不记为通过，也不修改原测试绕过依赖。

## 8. 参考 hcomm 的 HCCL 共存最小修改方案（暂缓实施）

2026-11-21 决定：先记录方案，后续跑模型遇到 HCCL 共存问题时，再根据实际失败路径处理。
本节仅为候选设计，未实施、未完成真机验证；本次不修改代码，也不增加 CANN/HCCP 接口或补丁。
源码分析基于本地 hcomm `dd21371a3` 的 A3 / DEVICE 路径，不代表所有 CANN 版本的接口能力。

目标是保留 MF → OpenDccTransportManager → openDCC HCC → Genetty 的调用关系，
在 openDCC 内调整 Device 资源管理、提交和完成通知，继续通过 RoCE 连接 Kunpeng CX7。
KV 数据仍直接在 A3 HBM 与 CX7 所在 Host DRAM 间传输，不增加 A3 DRAM 中转。

### 8.1 最小修改范围

| 位置 | 候选修改 |
|------|----------|
| Device Context / wrapper | 通过公共网络资源管理层打开网络设备并持有引用，获取指定 IP 的 Rdev；释放时归还引用 |
| Device Queue | 使用 `RaAiQpCreate` 创建 AI QP，保存 `AiQpInfo`，对接设备侧提交与完成状态 |
| Device TS / 设备侧执行模块 | 增加最小 AICPU 执行链路：READ/WRITE WQE → Drain → 完成通知 |
| Verbs 建连信息及 Host 连接资源 | 交换 Drain 控制内存的地址、长度和 rkey，并管理该内存生命周期 |
| under_api、构建及测试 | 补齐所需动态接口、设备模块构建和对应验证 |
| MF TransportManager、HCC 对外接口 | 以保持现有接口为目标，通过 Genetty WC 屏蔽底层完成机制变化 |

1. **统一网络资源生命周期。** 当前 `OpenTsd → InitRa → OpenRdmaDevice` 改为通过共同的
   网络管理层获取资源，参考 hcomm 的 `HcclNetDevOpen/Close` 与 `NetworkManager`。
   openDCC 只管理自身 QP、MR 和通知资源；不单独关闭 HCCL 仍在使用的 RA/TSD/Rdev。
   仅在 openDCC 内新增引用计数不能保护 HCCL 的引用。`RaRdevGetHandle` 只按物理卡查询缓存，
   不提供引用管理或按 IP 选择能力，不能单独替代资源获取流程。
2. **替换 QP 创建，尽量保留建连方式。** `DeviceVerbsQueue::Initialize()` 使用 `RaAiQpCreate`，
   保存设备侧 QP 信息。仍以现有 QPN/PSN/GID/MTU 交换和 `RaTypicalQpModify` 建连为目标，
   不整体引入 hcomm Channel 握手协议；AI QP 与 CX7 的兼容性必须先验证。
3. **补齐设备侧执行。** AI QP 的设备侧地址不能在 Host 上直接使用。增加最小 AICPU 模块负责
   构造 WQE、提交、Drain 和通知，调整或替代当前 `DeviceTsWriter` 路径。
   初版沿用每个 Queue 最多一个未完成请求的约束，不增加多 QP 调度或任务池。
4. **保持上层完成语义。** `DeviceVerbsQueue::Poll()` 查询本队列设备任务完成状态，
   未完成返回 0，确认 RDMA 完成后转换为原有 `genetty_cq_wc_t`，保留 usr_ctx、操作类型及 genetty_id。
   执行失败必须传播，不能把 Kernel 已提交或 doorbell 已执行视为 RDMA 完成，
   也不在 Poll 内增加长时间阻塞等待。
5. **补齐 Drain 控制资源。** hcomm A3 的 Drain 使用带 FENCE 的 RDMA READ 和本地 Notify。
   沿用该方式时，CX7 端需注册一小块可远端读取的专用控制内存，交换描述并在销毁时释放；
   Device 端需配套通知资源。该内存仅用于完成确认，不承载 KV 中转。
6. **按依赖顺序销毁。** 停止提交并结束设备任务后，释放 QP、通知资源及 MR，最后归还共享网络引用；
   设备任务仍引用的资源不能提前释放。新增依赖限定在 Device RDMA 路径。

### 8.2 实施前提与后续验证

先验证两个前提，再决定是否实施上述修改：

- **共享资源接口：** 目标 CANN 是否允许外部安全持有网络资源引用，并获取指定 IP 的 Rdev。
  本地 hcomm 使用内部 `NetworkManager::GetRdmaHandleByIpAddr`，不能直接假定 openDCC 可调用。
  需核对实际动态库导出、接口约定及与 HCCL 是否使用同一资源管理实例；不强转私有对象。
  若缺少受支持的接口，可能仍需要 CANN 提供薄封装，当前不实施该扩展。
- **异构数据通路：** AI QP 是否能沿用现有参数交换与 CX7 完成建连、READ/WRITE 及 Drain，
  设备任务完成通知能否可靠映射为 Genetty 完成事件。不能仅替换创建函数后继续使用原 Host 轮询链路。

后续跑模型出现初始化失败、KV 传输超时或销毁异常时，先确认是否属于同进程、同卡网络资源共存问题，
再按实际证据启用本方案。届时验证独立初始化、HCCL 先初始化、openDCC 先初始化、并发传输，
以及 openDCC 销毁后 HCCL 集合通信仍可正常运行。
模型验收仍仅覆盖 128K/256K，性能与原路径在相同条件下比较，不预先承诺性能达标。

源码阅读入口（相对本仓根目录）：

- `src/openDCC/genetty/csrc/verbs/genetty_verbs_device_wrapper.cpp`
- `src/openDCC/genetty/csrc/verbs/genetty_verbs_device_queue.cpp`
- `src/openDCC/genetty/csrc/verbs/genetty_verbs_device_ts.cpp`
- `src/openDCC/genetty/csrc/verbs/genetty_verbs_info.h`

hcomm 对照入口（相对 hcomm 仓根目录）：

- `src/base_comm/resources/endpoints/aicpu_ts_roce_endpoint.cc`：共享网络设备与 Rdev 获取。
- `src/legacy/ascend910/platform/common/misc/network_manager/network_manager.cc`：资源引用管理。
- `src/legacy/ascend910/platform/resource/transport/host/transport_ibverbs.cc`：AI QP 创建。
- `src/legacy/ascend910/platform/resource/transport/device/transport_device_ibverbs.cc`：设备提交及 Drain。



## 9. A3 与鲲鹏 CX7 的共享 Rdev 实施（历史定制 HCOMM 版本）

本节保留原测试实现与证据；当前代码已移除这一依赖，配置与验证状态以文首 2026-11-28 更新为准。

在冻结的 hcomm `f7986e1c` 上提供 `HcommDeviceRdmaAcquire` 和
`HcommDeviceRdmaRelease`。接口通过同一个 `NetworkManager` 持有 A3 网络引用，并按
RoCE IP 获取设备侧 Rdev。设备端和 HCCL 的引用未全部归还时，管理器保留共享 Rdev。
本轮将补丁构建成测试容器的只读动态库覆盖层，沿用原 CANN、驱动、`libra.so` 和
`aicpu_hcomm.tar.gz`。部署时可用动态库映射和构建哈希核对实际版本。

`MF_OPENDCC_A3_SHARED_RDEV=1` 启用该通路。Prefill 在已有 Genetty 建连步骤中创建 AI QP。
CX7 和 A3 对端分别为连接注册一块只允许远端读取的控制 MR。A3 上的
`HybmRdmaAicpuPostSend` 在发送队列容量内每批最多提交 127 个业务描述符，再提交带 FENCE 的
READ，并在完成后触发本卡 Notify。CX7 建连记录导出 Host 实际配置的 READ 深度，
A3 按 min(16, peer_depth) 分组，组首与批尾保留 FENCE。旧记录缺少深度时每条 READ 加 FENCE。
设备流在 `aclrtWaitAndResetNotify` 之后记录 ACL Event。Genetty 等待 Event、
核对设备任务提交结果，再向 HCC 返回工作完成信息。完成未获确认时保留设备任务引用的资源。
销毁时先停止提交和 Drain，随后释放 QP、控制 MR 和通知资源，最后归还设备网络引用。

模型运行时启用 `MF_HYBM_RDMA_USE_OPENDCC=1`，将 HCOMM RDMA、强制未注册传输和
swap 置零。CX7 启用 `MF_OPENDCC_HETEROGENEOUS_ONLY=1`，同类 Host 间只交换 BM 元数据。
Prefill 保留同机 A3 与异构 CX7 两类数据连接，维持原 32 个 DRAM 段的可达性。Prefill 的
40 GiB 本地段沿用原对照的 512 MiB 大页资源。功能取证使用
`MF_OPENDCC_TRACE_COMPLETIONS=1`，性能阶段关闭该开关以保持运行日志级别一致。
`MF_OPENDCC_DEVICE_PATH_MTU=4096` 在设备侧尚未获得路径 MTU 时提供已核对的链路值。
独立通路和 HCCL 共存均通过 A3 201 逻辑卡 0 与鲲鹏 177 `mlx5_3/1` 验证。

| 真机验证项 | 观察结果 |
| --- | --- |
| 独立 openDCC | 双向各 64 KiB，含数据、保护区和两次分段完成检查，双方退出 0 |
| HCCL 先初始化 | 获取和归还 openDCC 引用时的网络引用数为 2 → 1。22 次并行 AllReduce 全部校验通过。WRITE 与 4 次 AllReduce 重叠，READ 与 1 次重叠 |
| openDCC 先初始化 | 获取时网络引用数为 1，HCCL 初始化后归还 openDCC 时仍有 1 个引用。26 次并行 AllReduce 全部校验通过。WRITE 与 5 次重叠，READ 与 2 次重叠 |
| 销毁后验证 | 两轮中 openDCC 销毁后 AllReduce 仍校验通过。A3 逻辑卡 0 和 2 的试验 QP 清零，CX7 保留原 GSI |
| 同机 A3 批量传输 | A3 逻辑卡 0 HBM ↔ 逻辑卡 2 映射的 DRAM，两方向各 1024 条描述符、64 MiB，数据和保护区通过，双方退出 0，QP 清零 |
| A3 到 CX7 批量传输 | A3 逻辑卡 0 HBM ↔ 鲲鹏 177 DRAM，两方向各 1024 条描述符、64 MiB，数据和保护区通过，双方退出 0，A3 QP 清零 |

模型矩阵沿用 GLM5.2 030 同组正式归档。128K 为 DP2、TP8、DCP1、模型上下文上限
262144，Prefill/Decode 的显存利用率为 0.90/0.92。256K 为 DP2、TP8、DCP8、模型上下文
上限 262400，显存利用率为 0.85/0.92。两套配置的 Prefill/Decode `max-num-seqs`
均为 1/32。128K 保留 C16 控制轮，并在一次 80 条 C8 预热后顺序跑控制轮和
C2、C4、C8、C12、C16，每档 160 条。256K 在一次 40 条 C4 预热后顺序跑五档，
每档 80 条。两种长度均生成 256 token。逐样本核验覆盖 1480 个完整后缀和首个后缀块。

本轮的补丁、构建清单、探针日志、数据目录和启动脚本见
`output/opendcc-128k-79b7a0bf-20261121T151750Z/shared-rdev/`。联合探针重叠及资源核验见该目录下的
`probe/coex-summary.json`。模型业务及性能按实际阶段日志和配对结果判定。


### V7 的 128K 与 256K 正式结果

V7 的业务描述符不单独请求 CQE，每批的末尾 fenced READ 仍请求硬件完成。相同双对端压力探针
在 A3 发起端观测到的 CQE 从 540672 减到 16384。正式测试打开共享 Rdev 和 openDCC，
并使用冻结的服务参数、模型与 AISBench。两个序列长度均保留一次预热，五档在同一实例依次运行。
复跑实例使用独立 engine_id 和 SPT_NOENV 进程取证设置。

128K 预热 80/80，C16 对照及每个正式档均为 160/160，合计 1040/1040。256K 预热 40/40，
每档均为 80/80，合计 440/440。两组共有 1480 个不同的完整后缀和首个后缀块。
两组 16 个 CX7 端口均有双向计数增量，Prefill 的 RoCE 发包和收包错误增量为零。

| 并发 | 128K 输出 token/s | 128K P95 TTFT（秒） | 256K 输出 token/s | 256K P95 TTFT（秒） |
| --- | ---: | ---: | ---: | ---: |
| C2 | 48.28 | 7.42 | 25.79 | 9.63 |
| C4 | 72.19 | 12.02 | 41.29 | 13.20 |
| C8 | 79.25 | 22.39 | 67.67 | 19.40 |
| C12 | 78.96 | 36.03 | 79.48 | 31.42 |
| C16 | 79.96 | 48.02 | 80.01 | 42.24 |

128K 配对性能未达到逐项零回退标准。正式五档的输出吞吐较 HCOMM 低 13.90% 至 43.02%。
按完全相同的输入比较，128K openDCC 与 HCOMM 的生成正文有 98/1040 条完全相同，
同一 HCOMM 后端的两次独立运行有 93/1040 条完全相同。

精确指标与输入凭证见本次归档的 `shared-rdev/performance-128k-perf-v7` 和
`shared-rdev/performance-256k-perf-v7`。测试结束后两台 A3 的 QP 清零，
四台鲲鹏恢复为原 GSI QP，Prefill 的 512 MiB 大页数量恢复至试验前的配置。

### V8 的 128K 配对复测

同一冷启动实例执行一次 C8 预热、C16 控制轮和 C2/C4/C8/C12/C16 正式阶段。
预热 80/80，其余各阶段 160/160，合计 1040/1040，全部排空。Prefill 和 Decode
运行实参匹配 030 同组配置，Prefill 实际加载库哈希匹配 V8。

| 并发 | HCOMM 输出 token/s | V8 输出 token/s | HCOMM P95 TTFT（秒） | V8 P95 TTFT（秒） |
| --- | ---: | ---: | ---: | ---: |
| C2 | 56.08 | 55.00 | 5.46 | 5.16 |
| C4 | 97.18 | 97.67 | 7.39 | 6.97 |
| C8 | 136.84 | 132.66 | 14.52 | 16.52 |
| C12 | 138.57 | 140.11 | 22.10 | 22.01 |
| C16 | 139.64 | 134.53 | 28.80 | 31.43 |

按此前逐阶段、逐项零回退统计，V8 标记为未通过。预热窗口为 2948.87 秒，HCOMM 为 2932.38 秒。
原始详单的 1040 条均有非空生成正文和 131072/256 token，与配对 HCOMM 的正文有 87/1040 条完全相同。
相同 HCOMM 后端的两次独立运行有 93/1040 条正文相同，保留各条输出哈希，不把跨运行正文差异记作文本等价通过。
16 个 CX7 端口均有双向流量，A3 RoCE 收发错误增量为零。两个 32 位接收计数按单次回绕计算，
假设和原始快照见网络差值记录。模型、Host 池已回收，A3 QP 清零，CX7 恢复 GSI。
完整配对指标、数据清单和正文哈希见 shared-rdev/performance-128k-perf-v8。

### V9 的 READ 窗口验证

V9 两端隔离构建成功，显式选择 openDCC 的 53 项相关 UT 全部通过，包含可选 READ 深度字段和旧记录兼容性。
双对端压力探针对 A3 映射 DRAM 与鲲鹏 CX7 DRAM 各完成每方向 8 GiB，128 轮数据及保护区校验通过。
CX7 导出的 responder 深度为 16，探针结束后 A3 QP 清零、CX7 恢复 GSI。
双对端平均 READ 窗口为 V8 7.460 ms、V9 4.548 ms，WRITE 为 19.103 ms、21.909 ms。
数据见 shared-rdev/probe/window-performance.json，仅比较交错双对端的均值。
V9 的 128K 与 256K 矩阵分别完成 1040/1040 和 440/440，请求完整性、阶段排空、实际加载库及冻结配置均核对通过。

### 当前 Prefill 优先口径（2026-11-22 最新澄清）

主指标为相对原始 HCOMM 的 Prefill 输入吞吐，总吞吐同时记录；Decode 仅保留数据，不作验收门槛。
输入 token/s 包含外部 KV 命中 token，采用完整请求阶段窗口，不能当作纯 Prefill 内核计算吞吐。
固定输入/输出 token 数使输入吞吐与总吞吐的相对变化一致。历史逐项零回退和 Decode 5% 字段仅保留旧口径。

#### V9 完整测试结果

128K 一次 C8 预热 80/80，C16 控制轮和五档正式各 160/160，共 1040/1040。
256K 一次 C4 预热 40/40，五档正式各 80/80，共 440/440。
两组都在同组实例中复用唯一一次预热，六节点 PID 采样保持一致；1480 个完整后缀及首后缀块 SHA 均唯一。
实际 Prefill/Decode 实参与 030 最近对应组一致，证明见 revision-9/input-config-verification.json 和 warm-reuse-verification.json。

| 并发 | 128K Prefill token/s | 相对原 HCOMM | 128K 总 token/s | 256K Prefill token/s | 256K 总 token/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| C2 | 28449.27 | -0.92% | 28504.84 | 26088.73 | 26114.21 |
| C4 | 51167.90 | +2.83% | 51267.84 | 43606.35 | 43648.93 |
| C8 | 72859.99 | +4.00% | 73002.30 | 67857.75 | 67924.02 |
| C12 | 73597.57 | +3.74% | 73741.32 | 85590.98 | 85674.57 |
| C16 | 71414.61 | -0.11% | 71554.09 | 89149.61 | 89236.67 |

128K 的 Prefill 提升未覆盖全部并发：C4/C8/C12 本轮提升约 2.83%/4.00%/3.74%，C2/C16 为 -0.92%/-0.11%。
256K 原 HCOMM 只有不同正式后缀的 C8 历史参照，输入吞吐 72050.77 token/s；本轮 V9 C8 为 67857.75 token/s。
历史 C8 直接接预热，本轮接 C2/C4，因此该差值只作历史参照，不标作严格配对，也不填作其余并发的 HCOMM 基线。
已有同输入的前版 256K 完整记录为 openDCC V7，版本间对比与输入 SHA 校验见分层报告。

#### KV 加载、客户端耗时与网络观测

128K V9 相对原 HCOMM 的 C2/C4，SDK 记录的 batch_get 均值下降 17.10%/10.94%，C8/C12/C16 未下降。
完整 Backend.get 在 m_store.get → batch_get_into_layers 外计时；SDK 内部累计计时的更细边界未核查。
两种计时及按完成时刻上报的量均保留，不把它们称为纯 DMA 窗口。

256K 同输入 V7→V9 的 C2，SDK batch_get 从 446.40 降至 178.11ms，P侧 Prefill 从 4.8124 降至 4.4974s。
客户端 TTFT 均值减少 393.26ms，首输出后增加 561.54ms，请求 E2E 增加 168.28ms。
C8 对应 batch_get 从 732.24 降至 229.37ms，TTFT 减少 1774.91ms，首输出后增加 2167.65ms。
收益抵消可关联到首输出后的生成段；MTP 验证轮数/接受率也变化。尚不能将唯一根因定为框架调度。
P/D 请求队列和 Prefill/Decode 直方图、逐 worker get 分布与桶边界、SDK 逐 rank 窗口分位均已保存。
不同聚合范围的均值不直接相加为精确关键路径，纯计算、元数据查询、底层传输及独立调度时间未全部分离。

| 长度 | 正式五档 TX 均值范围 Gbit/s | 最高同步 1秒 TX Gbit/s | 正式窗口最小覆盖率 |
| --- | ---: | ---: | ---: |
| 128K | 84.60–220.27 | 664.07 | 99.43% |
| 256K | 11.55–39.59 | 261.08 | 99.47% |

带宽覆盖 177/178/27/32 全部 16 个目标 CX7 端口。RDMA 硬件字节计数按 4 字节单位和真实单调时钟间隔换算；
逐端口、逐主机与四台合计均值/1秒峰值及时间图见 shared-rdev/telemetry-v9。
均值包含观测阶段内空闲，峰值先按同秒求和再取最大。TX>1 Gbit/s 的活跃1秒窗口条件均值另列，不能当作精确 DMA 窗口带宽。
Byte 采样无跳采，原始及压缩日志 SHA256 已核对。其他统计首个间隔约 6.56–9.34s，随后约 5s。
V9 128K 预热早期没有1秒连续数据，只覆盖末段约18.08%；256K 预热完整覆盖。HCOMM/V8 没有可补造的历史1秒时序。

BatchGet 字节量包含 A3 最终 DRAM 和鲲鹏 DRAM，逐 worker 调用时间可以重叠。
API 字节/累计秒数不能视作四台 Host 合计加载带宽；硬件 TX 包含协议流量。
业务记录缺少仅鲲鹏 payload 与 DMA 起止配对，精确加载窗口有效带宽标为未测得。
正式阶段端口错误/发送丢弃、ECN/CNP、PCIe stalled 累计事件增量为零，已采样 PCIe stalled gauge 为零；
PFC 接收暂停占观测端口时间约0.037%–0.255%，不等同请求阻塞比例。
计数语义及 PFC 微秒单位见 [Linux mlx5 文档](https://docs.kernel.org/networking/device_drivers/ethernet/mellanox/mlx5/counters.html)。

原始详单均为非空正文及约定 token 数。128K V9/HCOMM 正文完全相同为78/1040，同HCOMM独立重复为93/1040；
256K V9/V7 为0/440，不据此宣称跨运行文本完全等价。每档只有一次正式测量，不声称小幅差值具有统计显著性。

#### 验证、回收与复现索引

V9 两端隔离构建成功，53 项相关 UT 通过。双对端每方向各8GiB、128轮数据和保护区校验通过。
HCCL 两种初始化顺序下均完成并发 AllReduce，并验证 openDCC 关闭后集合通信仍正常。
此前详细128K路径记录确认16个worker、2880段业务HBM范围、四台Host直接双向DMA，范围外DMA和传输错误均为零；
V9 实际加载库和选路配置均已核对，A3 swap=0，无回退。
两组结束后两台A3硬件QP清零，四台Host回到原GSI，自有模型、缓存池、元数据及采样进程均正常关闭。
512MiB HugeTLB 全局及八个NUMA节点恢复为原始零。原工作区分支和既有改动保留，未提交或推送。

主表见 performance-128k-perf-v9/throughput-priority.csv、performance-256k-perf-v9/throughput-priority.csv。
分层说明、图表、原始输入 SHA 和可复现脚本见 shared-rdev/layered-performance-v9/分层性能对比.md。
最终机器核对与交付索引见 shared-rdev/revision-9/final-verification.json。
