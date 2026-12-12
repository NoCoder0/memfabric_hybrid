# 备选方案｜同机 A3 走 SDMA，鲲鹏 CX7 走 OpenDCC RDMA

| 项目 | 内容 |
| --- | --- |
| 状态 | 备选设计，尚未实现，不能直接套用配置上线 |
| 基线 | `feat/kunpeng-dram-v4`，`97cd7d62` |
| 编写 | Codex，根据本分支代码审阅整理 |
| 创建及更新 | 2026-12-12 |
| 关联 Issue / PR | 尚未关联 |

## 1. 概述

同一 BM 池中，Prefill 进程需要把同机另一张 A3 所贡献的 Host DRAM 和远端鲲鹏 DRAM 中的 KV 块读入本卡 HBM，也需要反向写回。
建议保留一套 BM 句柄、Rank 编号和 GVA 布局。同机 A3 用已有的共享映射和 SDMA 算子，
访问鲲鹏用已有的 OpenDCC RDMA 算子。让同机传输不占用数据 QP，同时保留访问其他 A3 内存的能力。

本方案只覆盖普通 BM、Host 发起、默认集群角色、池内共享 DRAM 和本地 HBM 缓冲区。
**例子里的“Rank 0 的内存”指 Rank 0 贡献的 DRAM**。本地 HBM 可以作为已注册的拷贝源或目的。
第一版沿用鲲鹏无 HBM 约束，各端 `maxHBMSize=0`，不承诺导出可供其他 Rank 访问的 HBM 池。
不改 TRANS、SHM、OFFLOAD、Provider/Proxy、原生 RDMA、HCOMM 和 Genetty 的建链实现。
下文代码片段是建议修改，省略外围上下文。现有函数名按基线给出，新增类型均标为拟新增。

## 2. 用例及验收边界

假设 Rank 0、1 是同服务器的两张 A3，Rank 2、3 分别是两台鲲鹏 CX7。表中只列不同 Rank 之间的关系。

| Rank 对 | 交换 Entity 及 Slice 元数据 | 建立设备侧共享映射 | 建立 OpenDCC 数据 Tunnel | 期望数据路径 |
| --- | --- | --- | --- | --- |
| 0–1 | 是 | 是 | 否 | 本机 A3 之间直接 SDMA |
| 0–2、0–3、1–2、1–3 | 是 | 否 | 是 | OpenDCC RDMA |
| 2–3 | 是 | 否 | 否 | 仅元数据，禁止数据拷贝 |
| 扩展用例，另一台服务器上的 A3 | 是 | 否 | 是 | 保留跨服务器 A3 RDMA，即使在同一超节点 |

四 Rank 示例预期有 4 对异构数据连接。连接对数与底层 QP 数分别统计，同一对可能有多个 QP。
每对通路双方必须作出相同决策。不能让一端进入 `ConnectRank` 等待，另一端决定跳过。

## 3. 方案设计

### 3.1 配置与启用范围

建议使用已有 C 接口 `smem_bm_create_option_t::tagOpInfo` 和 Python 的 `tag_op_info`。
保留原 BM 的 `dataOpType=SMEMB_DATA_OP_DEVICE_RDMA`，由 HYBM 解析层配置后覆盖本端协议掩码。
两种构建均启用 `BUILD_OPENDCC`，A3 用 `ASCEND_NPU`，鲲鹏用 `NO_XPU`。

| 参数 | A3 进程 | 鲲鹏进程 |
| --- | --- | --- |
| `tag_op_info` | `DEVICE_SDMA:DEVICE_RDMA` | `:DEVICE_RDMA` |
| `MF_HYBM_RDMA_USE_OPENDCC` | 1 | 1 |
| `MF_HYBM_RDMA_USE_HCOMM` | 0 | 0 |
| `MF_OPENDCC_HETEROGENEOUS_ONLY` | 0，保留跨机 A3 连接 | 1，沿用 Host 同类跳过逻辑 |
| `MF_OPENDCC_RDMA_IP` | Device provider 沿用设备选择 | 本机 CX7 的 RoCE 地址 |
| HYBM 最终协议掩码 | `SDMA \| DEVICE_RDMA`，数值 6 | `DEVICE_RDMA`，数值 4 |

不新增环境变量或公共 API。保留现有控制网和 RDMA 网配置。各 Rank 的 `maxDRAMSize`、`maxHBMSize`、
`enable56BitsGva` 满足 [SmemBmConsistencyConfig](../../src/smem/csrc/smem_bm/smem_bm_entry.h) 的一致性约束。
鲲鹏的空第一层必须保留。单写 `DEVICE_RDMA` 只有一层，会被 `ImportForLayerProtocols` 拒绝。
此分支按冒号拆成有序协议槽，旧式 `tag0:HOST_RDMA:tag1` 会被解析器拒绝。

**建议把这两种有序模板作为特性入口。** 仅当 OpenDCC 开启、普通 BM 且本地平台与模板匹配时启用新选路。
无 Tag 的纯 RDMA 保持原行为。仅按位配置 SDMA + RDMA、未填写模板的现有 Entity 仍用原后端。
启用新模板的参与者一起升级，不做新旧语义的滚动混用。

### 3.2 从 Rank 0 看一次 Join

1. [InitTagManager](../../src/hybm/csrc/entity/hybm_entity_default.cpp) 调用
   [TagInfoInit](../../src/hybm/csrc/entity/hybm_entity_tag_info.cpp)，Rank 0 最初只有自己的 `[2,4]`。
2. `InitSegment` 创建内存段，初始化物理拓扑。导出时 `ExportEntityExchangeInfo` 写入
   [EntityExportInfo](../../src/hybm/csrc/entity/hybm_entity_default.h)。
3. [SmemBmEntry::Join](../../src/smem/csrc/smem_bm/smem_bm_entry.cpp) 将 Entity 放入
   `RankFullInfo.baseInfo`，各 Slice 放入 `externalInfo`，通过 GroupManager 交换。
4. `OnAddToWhitelist → ImportPeerEntities → hybm_import → ImportEntityExchangeInfo`。
   先导入分层、拓扑和 provider，随后 `ImportPeerSlices` 处理 GVA、共享句柄和 MR 信息。
5. `OnEstablishConnection` 先 `hybm_mmap`，再 `hybm_transport_connect`。只有完成这两步才把可用通路交给数据算子。

Rank 0 导入完成后的逻辑视图如下。假设本机有效拓扑是 (P, S)，物理卡号 0、1。

| rankId | rankLayers_[rank] | rankTopologies_[rank] | OpenDCC provider | Rank 0 的决策 |
| --- | --- | --- | --- | --- |
| 0 | [SDMA, RDMA] | (P, S, 0) | DEVICE | 自身沿用本地拷贝 |
| 1 | [SDMA, RDMA] | (P, S, 1) | DEVICE | 两层都匹配，校验同机和映射后用 SDMA |
| 2 | [空, RDMA] | (无效, 无效, -1) | HOST | 仅第二层匹配，走 RDMA |
| 3 | [空, RDMA] | (无效, 无效, -1) | HOST | 仅第二层匹配，走 RDMA |

Layer 下标表示同一位置上的协议是否共同支持。`superPodId`、`serverId` 不用作数组下标。
`GetRank2RankLayers` 比较同一位置、非空且相等的项。普通 `ResolvePeerProtocols` 随后按拓扑过滤。
本模式需要进一步明确只有同机 A3 走 SDMA。原规则还允许同超节点跨服务器 SDMA，不能直接当作本方案的最终决策。

### 3.3 修改一，限定后端选择和协议传参

涉及 [hybm_entity_default.cpp](../../src/hybm/csrc/entity/hybm_entity_default.cpp)、
[hybm_entity_tag_info.h](../../src/hybm/csrc/entity/hybm_entity_tag_info.h)、
[compose_transport_manager.cpp](../../src/hybm/csrc/transport/protocol/compose/compose_transport_manager.cpp)。

在 `InitTagManager` 已得到 `layerProtocols` 的分支识别模板。建议在每个 Entity 独享的
`HybmEntityTagInfo` 增加只在初始化期间赋值的 `bool useOpenDccLayers_{false}` 和只读访问方法。
该对象已由 Entity、Compose 和 HostComposeDataOp 共享，无需三处分别解析字符串。
下面的 `EnableOpenDccLayers` 和 `UseOpenDccLayers` 为拟新增内部方法。

```cpp
const bool bm = options_.bmType == HYBM_TYPE_HOST_INITIATE && options_.scene == HYBM_SCENE_DEFAULT &&
                options_.clusterRole == HYBM_CLUSTER_ROLE_DEFAULT;
if (OpenDccEnabled() && bm && layerProtocols.size() == 2 &&
    layerProtocols[1] == HYBM_DOP_TYPE_DEVICE_RDMA) {
#if defined(ASCEND_NPU)
    if (layerProtocols[0] == HYBM_DOP_TYPE_SDMA) {
        tagManager_->EnableOpenDccLayers();
    }
#elif defined(NO_XPU)
    if (layerProtocols[0] == HYBM_DOP_TYPE_DEFAULT) {
        tagManager_->EnableOpenDccLayers();
    }
#endif
}
```

在 `LoadExtendLibrary` 复用上一步的结果。现有 UT 有绕过 `InitTagManager` 的直接调用。

```cpp
useOpenDcc_ = OpenDccEnabled() && (options_.bmDataOpType == HYBM_DOP_TYPE_DEVICE_RDMA ||
                                  (tagManager_ != nullptr && tagManager_->UseOpenDccLayers()));
```

沿用现有未编译、动态库载入失败和 HCOMM 冲突处理。不要把判定宽泛地改成 `mask & DEVICE_RDMA`，
否则 HOST_SHM、代理和其他组合也会切换后端。

`InitTransManager` 继续给 Compose 传完整掩码。仅在 `ComposeTransportManager::OpenTransport` 调用
RDMA 子类前复制配置，保留父对象的 `options_.protocol`。建议替换原来的单次 `OpenDevice(options)` 调用。

```cpp
Result ret;
if (opTypes == DEVICE_RDMA_PROTOCOL && options.useOpenDcc && options.protocol != opTypes) {
    auto childOptions = options;
    childOptions.protocol = opTypes;
    ret = transportManager->OpenDevice(childOptions);
} else {
    ret = transportManager->OpenDevice(options);
}
```

下方原有错误处理不变。[OpenDccTransportManager::OpenDevice](../../src/hybm/csrc/transport/protocol/opendcc/opendcc_transport_manager.cpp)
仍校验纯 RDMA、Host 发起、非代理和默认场景。不能直接改写 Entity 的 `bmDataOpType`，否则
`InitDramSegment` 和 `HostComposeDataOp::Initialize` 看不到 SDMA 位。Device 子类继续自行取得逻辑设备 ID。

### 3.4 修改二，修正拓扑采集时序和鲲鹏无效值

[MemSegment::InitDeviceInfo](../../src/hybm/csrc/mm/hybm_mem_segment.cpp) 的非 NPU 分支读完 machine ID 后就返回。
静态物理字段保持 `(0,0,-1)`。`SetRankTopology` 只检查前两个字段是否为无效哨兵，
所以 (0,0) 会被视作有效。另一方面 `Initialize` 先执行 `InitTagManager` 后执行 `InitSegment`，
A3 首次查询物理信息也可能过早。不能把 (0,0) 本身判为无效，真实 A3 可能使用这对 ID。

建议仅对启用分层 OpenDCC 的 Entity 调整以下位置，保留其他路径的初始化次序。

1. `InitTagManager` 仍负责解析协议。将本模式的本地拓扑写入推迟到 `InitSegment` 成功后、
   `InitTransManager` 之前。若继续保留早期写入，必须在此覆盖旧值。
2. `ExportEntityExchangeInfo` 用 `tagManager_->GetRankTopology(options_.rankId, topology)`
   读出这三项，确保本地选路和对端收到的是同一份快照。找不到本端记录时打印 Entity ID、Rank 并返回错误。
3. `ImportForLayerProtocols` 在写入远端拓扑前，对空第一层的 Host 模板也归一化为无效拓扑。
   这一规则只适用于该模式，绝不将普通进程的真实 (0,0) 改掉。

```cpp
if (tagManager_->UseOpenDccLayers()) {
    RankTopology local{};
#if defined(ASCEND_NPU)
    MemSegment::GetLocalPhysicalInfo(local.superPodId, local.serverId, local.devicePhyId);
    if (local.devicePhyId < 0) {
        local = RankTopology{};
    }
#endif
    tagManager_->SetRankTopology(options_.rankId, local.superPodId, local.serverId, local.devicePhyId);
}
```

[RankTopology](../../src/hybm/csrc/entity/hybm_entity_tag_info.h) 默认已有无效值。导出时使用其
`superPodId`、`serverId`、`devicePhyId`，不要随后再次用 `GetLocalPhysicalInfo` 覆盖。
`phyDevId` 是代理配对字段，保持原有 `LocalPhyDevId()` 赋值，不参与本设计的同机判断。

**Rank 2 导出示例**（逻辑值，字节序仍由原接口负责）

| Entity 字段 | 拟导出值 |
| --- | --- |
| `magic / rankId` | `ENTITY_EXPORT_INFO_MAGIC / 2` |
| `layerCount / layers` | `2 / [DEFAULT, DEVICE_RDMA, 0, 0, 0, 0, 0, 0]` |
| `superPodId / serverId / devicePhyId` | `0xFFFFFFFFU / 0x3FFU / -1` |
| `nic` | `device#tcp://<控制网地址>:<实际监听端口>;`，由 Compose 包装 |
| `transportPrivateData` | `ip` 为空，两个 Key 字按大端写入 `MEMORY_FORMAT` 和 `HOST_RDMA_GENETTY` |

不改变 `AppendEntityExportInfo`、`ReadEntityExportInfo` 的字段顺序或长度。
[OpenDCC Prepare](../../src/hybm/csrc/transport/protocol/opendcc/opendcc_transport_manager.cpp)
已按格式、长度和枚举校验 provider。建议为其增加只读查询
`Result GetPeerProvider(uint32_t rank, genetty_type_t &provider) const`，复用 `FindPeer` 和 peer 锁。
在 `ImportEntityExchangeInfo` 的 `ImportForTransportManager()` 成功之后，对本次新增的非自身 Rank
检查模板与已解码 provider 一致，缺少 peer、非法模板或不一致则记录两端 Rank、层数和返回码，撤销本次导入并返回错误。
不要在公共 Tag 解析器中引入 HCC 类型。相关调用放在 `BUILD_OPENDCC` 保护下。

### 3.5 修改三，每个对端只决定一次目标通路

在 [HybmEntityTagInfo](../../src/hybm/csrc/entity/hybm_entity_tag_info.cpp) 中拟新增下列内部类型和接口。
`rankLayers_` 和 `rankTopologies_` 保存交换结果。新增表仅保存本模式下本端到对端的决策，
不改变原来的 `ResolvePeerProtocols`、`GetRank2RankLayers` 和非 OpenDCC 行为。

```cpp
enum class BmPeerPath : uint8_t { UNKNOWN, LOCAL_SDMA, RDMA, METADATA_ONLY };

struct BmPeerRoute {
    BmPeerPath path{BmPeerPath::UNKNOWN};
    bool ready{false};
};

std::unordered_map<uint32_t, BmPeerRoute> peerRoutes_;
```

建议由 Entity 在上一步验证完两端身份后调用拟新增的
`SetPeerPath(rank, path)`。本地和对端都已校验为两个槽，第二槽必须为 RDMA。
下列伪代码中的 `localHost` 和 `peerHost` 分别表示已确认的 Host provider。
`GetTopologyPair` 仅在两个 DEVICE 端之间使用。

```cpp
BmPeerPath path = BmPeerPath::RDMA;
if (localHost && peerHost) {
    path = BmPeerPath::METADATA_ONLY;
} else if (!localHost && !peerHost) {
    bool known = false;
    bool sameNode = false;
    tagManager_->GetTopologyPair(options_.rankId, rank, known, sameNode);
    if (known && sameNode) {
        path = BmPeerPath::LOCAL_SDMA;
    }
}
tagManager_->SetPeerPath(rank, path);
```

- 判断 DEVICE 同机前两端物理卡号都必须有效，未知时走 RDMA。跨机同超节点也走 RDMA。
  若 A3 进程开启了 `MF_OPENDCC_HETEROGENEOUS_ONLY`，会阻断跨机 A3 建链。建议在新模式下校验该冲突并明确报错。
  Host 侧仅允许同类跳过，在 `Prepare` 后用已有 `IsMetadataOnlyPeer` 确认策略一致。
- 拟新增 `GetPeerRoute(rank)` 按值返回快照，找不到返回 `UNKNOWN`。写操作复用 Tag 的独占锁，读操作复用共享锁。
  不得持有 Tag 锁调用设备 API、等待建链或再次调用会加同一把锁的函数。相同元数据重复导入保留已有状态，
  活跃 Rank 的身份变化须经过 Remove 后重新 Join。
- `ready` 表示已完成本地映射或 RDMA 建链。元数据节点完成 Join 但 `ready=false`。
  `UNKNOWN` 不能按仅元数据处理。`RemoveRankInfo` 同时清掉层、该模式的拓扑和路由。
- 此处只计划通路。**同机 SDMA 映射失败时不能单边退回 RDMA**。对端已按同机策略跳过 QP，
  退回需要双端协商。第一版沿用可重试的 `BM_P2P_NOT_READY`，永久失败终止本次 Join 并清理。

### 3.6 修改四，按描述符格式导入 DRAM

这是最需要先做独立验证的部分。两种描述符长度都是 `UNIFIED_EXCHANGE_SEG_INFO_SIZE`（192 字节），
但 `rankId`、`size` 等字段偏移不同。`LiteralExInfoTranslater` 只检查长度，不能靠长度判型。

| 发送端 | 本地类型与 Magic | 对端如何使用 |
| --- | --- | --- |
| A3 | [HostSdmaExportInfo](../../src/hybm/csrc/mm/hybm_vmm_based_segment.h)，`VMM_BASE_DRAM_SLICE_EXPORT_INFO_MAGIC` | 同机导入共享句柄，其他对端只取地址范围 |
| 鲲鹏 | [HostExportInfo](../../src/hybm/csrc/mm/hybm_conn_based_segment.h)，`DRAM_SLICE_EXPORT_INFO_MAGIC` | 只取地址范围，禁止将其解释为 HAL 共享句柄 |

**本地分配和注册。** 保留 `InitDramSegment` 在混合协议下的 `shared=true`。
[MemSegment::IsVmmSupported](../../src/hybm/csrc/mm/hybm_mem_segment.cpp) 还受 GVA V4、SoC、
共享文件描述符等条件限制。第一版 A3 贡献共享 DRAM 需要 VMM。若实际选中 ConnBased 且存在同机 SDMA 对端，
在建立该路径前明确报错，不可仅因掩码含 SDMA 就公布可用。复用
`AllocLocalMemory → RegisterMemoryRegion` 和 `ExportSliceExchangeInfo → QueryMemoryKey`。
A3 本地注册时验证 HVA 到 DVA 的转换。鲲鹏用 HVA 注册，跳过 HAL 设备映射。保留现有 MR 引用计数。

**建议将异构分流放在 `MemEntityDefault::ImportForSegment`。** 该函数已经读出每个描述符的 Magic，
可以访问本 Entity 的 Tag 和段对象。这样无需让两个段类互相依赖，也无需修改对外描述符。
建议在 Entity 内部新增用于跨机 DRAM 的记录和容器，仅本模式使用。

```cpp
struct RemoteDramRange {
    uint32_t rankId;
    uint64_t gva;
    uint64_t size;
};

std::map<uint64_t, RemoteDramRange> importedRdmaRanges_;
```

在 `IsDramSlice(magic)` 分支读完固定长度、加入 `dramInfos` **之前**，插入以下逻辑。
下列片段展示按 Magic 解码的核心，错误返回点需按现有风格记录 ERROR。

```cpp
RemoteDramRange range{};
if (magic == VMM_BASE_DRAM_SLICE_EXPORT_INFO_MAGIC) {
    HostSdmaExportInfo info{};
    auto ret = LiteralExInfoTranslater<HostSdmaExportInfo>{}.Deserialize(bytes, info);
    BM_ASSERT_LOG_AND_RETURN(ret == BM_OK, "Decode VMM DRAM failed, index:" << i << " ret:" << ret, ret);
    range = {info.rankId, info.gva, info.size};
} else {
    HostExportInfo info{};
    auto ret = LiteralExInfoTranslater<HostExportInfo>{}.Deserialize(bytes, info);
    BM_ASSERT_LOG_AND_RETURN(ret == BM_OK, "Decode conn DRAM failed, index:" << i << " ret:" << ret, ret);
    range = {info.rankId, info.gva, info.size};
}
```

这里 `bytes` 为原有的定长字符串。先检查 `desc[i].Read` 成功，未识别的 Magic 在本模式明确报错。
检查远端 Rank 的归属、GVA 所在 Rank 窗口、长度溢出和边界。空贡献走原有零容量流程，不能要求非空 MR。
对自身描述符保留原有语义。其余按下面的方式分流。

| 目标通路 | `ImportForSegment` 动作 | 后续 `Mmap` 动作 |
| --- | --- | --- |
| LOCAL_SDMA | 仅接受 VMM DRAM，原样加入 `dramInfos/dramIndex`，保留共享句柄 | 走原 `HybmVmmBasedSegment::Mmap`，确认有效 DVA |
| RDMA | 两种格式均可，记录范围，写回 `addresses[i]` 和 `entryKinds[i]=PeerSlice` | 仅登记远端 GVA，不调用 `HalMemImport` |
| METADATA_ONLY | 保留 Rank 和范围元数据，禁止向数据算子发布路径 | 无映射、无 QP |
| UNKNOWN | 失败，日志给出本端、对端 Rank 和描述符索引 | 不发布 |

具体落点与约束如下。

1. 提前分流的对端不放入 `dramInfos`，继续处理下一条。若 `addresses != nullptr` 返回对端 GVA。
   `entryKinds` 使用 `ImportEntryKind::PeerSlice`，保证 `ImportForTransportPrecheck` 仍能读取后续
   `SliceExportTransportKey`。层信息与内存 Key 分开交换。校验 Key 的 Rank 与当前 Slice 一致。
   有效非空 RDMA 范围缺少 Key 应返回错误。仅元数据的 Key 可读出后丢弃。
2. 对需登记的 RDMA 范围，建议在 `MemEntityDefault::Mmap` 的原两段映射成功后逐项调用
   `AddVaInfo({gva, 0, 0, size, HYBM_MEM_TYPE_HOST}, false, AddressOwnership::Imported)`。
   可用 `pendingRdmaRanges_` 暂存新条目，成功后移入 `importedRdmaRanges_`。两张表只处理本模式自行接管的记录。
   重复导入同一 Rank、起点和长度可复用。重复 GVA 对应不同范围时拒绝覆盖。不要移除其他 Entity 的 VA。
3. 对 SDMA 目标，在 `hybm_mmap` 成功后检查本次导入的每个非空目标 DRAM 范围，
   使用 `dramSegment_->CheckSdmaReaches(rank)` 和
   `FindAllocatedVaInfo(gva, size, HVM_GVA, out)` 确认对应条目有可用 `HVM_DVA`。
   不能只检查某个 Rank 曾映射过一块内存。`HybmVmmBasedSegment::Mmap` 对不可达项可能只登记 GVA 后返回成功。
   在该模式下建议在 VMM 进入仅 GVA 分支前，对已决定走 LOCAL_SDMA 的 DRAM 项直接报映射不可达。
   可由 [MemSegmentOptions](../../src/hybm/csrc/mm/hybm_mem_common.h) 传入内部布尔值，
   因跨机条目已在上一步分流，此断言只覆盖留下的远端 VMM DRAM 项。
4. 保留 `BM_P2P_NOT_READY` 重试语义。重试不重映射已成功条目，永久失败撤销本次新增的 VA、句柄及 Key。
   `UnmapRank / RemoveImported / RemoveAllImported / Unmap / ReleaseResources` 清理本 Entity 接管的范围。
   RDMA 范围只移除本 Entity 登记的 VA，不传给 `HalMemUnmap` 或 `HalMemRelease`。
   VMM 句柄仍由 [VMM 段](../../src/hybm/csrc/mm/hybm_vmm_based_segment.cpp) 释放。
   扩容 `OnAddSlices` 也走相同的 `hybm_import → hybm_mmap`，仅完成新范围映射后才允许访问。

### 3.7 修改五，建链与实际可达状态

建议在 [MemEntityDefault::ConnectTransport](../../src/hybm/csrc/entity/hybm_entity_default.cpp)
当前调用 `transportManager_->ConnectRank` 之前对本模式分流。这里已有 `dramSegment_`、
`tagManager_` 和 `dataOperator_`。避免让 Compose 猜测 SDMA 句柄是否映射成功。
示意代码放在现有 Rank 循环内，未启用新模式时继续原路径。

```cpp
const auto rank = ranks[i];
if (tagManager_->UseOpenDccLayers() && rank != options_.rankId) {
    const auto route = tagManager_->GetPeerRoute(rank);
    if (route.path == BmPeerPath::UNKNOWN) {
        BM_LOG_ERROR("Missing BM route, local:" << options_.rankId << " peer:" << rank);
        return BM_NOT_CONNECTED;
    }
    if (route.path == BmPeerPath::LOCAL_SDMA || route.path == BmPeerPath::METADATA_ONLY) {
        const bool sdma = route.path == BmPeerPath::LOCAL_SDMA;
        const bool ready = sdma && dramSegment_ != nullptr && dramSegment_->CheckSdmaReaches(rank);
        tagManager_->SetPeerReady(rank, ready);
        dataOperator_->CacheRankProtocols(rank, {});
        continue;
    }
}
```

这段以 3.6 已保证非空同机 Slice 全部映射成功为前提。若存在非空 DRAM 而 `ready=false`，
需要在 `Mmap` 中返回错误，不允许被上面 `continue` 吞掉。零贡献 Rank 可以 Join，未映射时不宣称 SDMA 就绪。
`OnAddSlices` 不重新调用 `ConnectTransport`，首次扩容从零变成非空时，必须在 `Mmap` 成功后刷新对应
本地路径的 ready 和算子缓存。用于刷新 SDMA 状态的同一段逻辑可由两个调用点共用。

建议在 `BuildRankProtocols` 的 `IsLocalUrma` 分支后、普通 `ResolvePeerProtocols` 之前增加下面的分支。
建链前读取计划通路，此时 `ready` 还不能为真。实际数据操作必须经过第 3.8 节的就绪检查。

```cpp
if (tagManager_ != nullptr && tagManager_->UseOpenDccLayers() && rankId != options_.rankId) {
    const auto route = tagManager_->GetPeerRoute(rankId);
    if (route.path == BmPeerPath::RDMA) {
        return {DEVICE_RDMA_PROTOCOL};
    }
    return {};
}
```

对 RDMA 路径，保留原来的 `ComposeTransportManager::ConnectRank` 和
[OpenDccTransportManager::ConnectRank](../../src/hybm/csrc/transport/protocol/opendcc/opendcc_control.cpp)。
重点修改以下几处。

1. `BuildRankProtocols` 在新模式下按已确认的对端路线返回 `{DEVICE_RDMA_PROTOCOL}` 或空列表。
   不要重新按同超节点规则加入 SDMA。`GetRankTransports` 的空缓存回退也必须遵守此限制。
   未启用时保留现有 `IsMetadataOnlyPeer` 和 `No transport connected` 处理，不能把所有空列表改成成功。
2. 在 `ConnectTransport` 中先检查 `ConnectRank` 返回值，再发布协议。
   用 `compose->GetTransport(HYBM_DOP_TYPE_DEVICE_RDMA)->GetConnectedProtocols(rank)` 核实实际 Tunnel，
   实现时先检查 Compose 和子对象非空。若返回成功却没有真实协议，记录 ERROR 并返回 `BM_NOT_CONNECTED`。
   成功后先 `tagManager_->SetPeerReady(rank, true)`，再 `dataOperator_->CacheRankProtocols(rank, connectedProtocols)`。
   失败时清掉该 Rank 的可用标志和缓存。不要持有 `connectedProtocolsMutex_` 调用子类。
3. `QueryDataLinkStates` 和 `CanReachDataOperators` 对本模式调用同一条状态判断，避免只看 RDMA QP
   或只看本地能力掩码。SDMA 返回 `ready && dramSegment_->CheckSdmaReaches(rank)`，RDMA 查询子类实时状态，
   仅元数据、未导入及已删除的 Rank 返回不可达。自身沿用原有处理。
4. `UnmapRank` 与 `RemoveImported` 在回收底层资源前先失效对应数据通路。清理 Tag、协议缓存和
   VA/MR 时覆盖失败重试与同号 Rank 重新加入。复用现有 Remove 和 Close 所有权，不能对共享映射重复释放。

Rank 0 建链结束时的预期状态如下。

| peer | 目标通路 | Compose 的 `connectedProtocols_` | 数据算子的 `rankProtocols_` | 数据链路查询 |
| --- | --- | --- | --- | --- |
| Rank 1 | LOCAL_SDMA | 空 | [SDMA] | 映射成功为可达 |
| Rank 2 | RDMA | [DEVICE_RDMA] | [DEVICE_RDMA] | 随 Tunnel 实时变化 |
| Rank 3 | RDMA | [DEVICE_RDMA] | [DEVICE_RDMA] | 随 Tunnel 实时变化 |
| 从 Rank 2 看 Rank 3 | METADATA_ONLY | 空 | 空 | 不可达，Join 可以成功 |

### 3.8 修改六，单次与批量拷贝使用相同通路

修改 [hybm_compose_data_op.cpp](../../src/hybm/csrc/data_operation/host/hybm_compose_data_op.cpp)。
`HostComposeDataOp::Initialize` 已支持同时创建两个算子。A3 持有 `HostDataOpSDMA`、`DataOpDeviceRDMA`，
鲲鹏的 Device RDMA 子管理器已由 [工厂](../../src/hybm/csrc/data_operation/host/hybm_data_op_factory.cpp)
识别为 `HostRdmaOpenDccTransportManager` 并选用 `HostDataOpRDMA`。保留这两处。

**缓存。** 在 `CacheRankProtocols` 给启用本方案的非自身 Rank 增加分支。复用原有
`orderedProtocols`、`appendProtocol`、数组边界检查和最终持锁写入逻辑，替换候选协议来源。

```cpp
if (entityTagInfo_->UseOpenDccLayers() && rankId != options_.rankId) {
    const auto route = entityTagInfo_->GetPeerRoute(rankId);
    if (route.ready && route.path == BmPeerPath::LOCAL_SDMA) {
        appendProtocol(HYBM_DOP_TYPE_SDMA);
    } else if (route.ready && route.path == BmPeerPath::RDMA) {
        appendProtocol(HYBM_DOP_TYPE_DEVICE_RDMA);
    }
} else {
    for (auto layer : entityTagInfo_->ResolvePeerProtocols({options_.rankId, rankId})) {
        appendProtocol(layer);
    }
}
```

`appendProtocol` 对 RDMA 要求 `protocols` 确实包含已连接协议。未就绪分支仍须用空数组覆盖旧缓存。
在 `GetPrioritedDataOperators` 中，对本模式的非自身 Rank 查不到缓存时直接返回空，禁止回退到
`ResolvePeerProtocols` 重建候选。由调用点记录 ERROR 和端点，阻止访问仅元数据节点。
保留自身路径及原有业务支持的拷贝方向，首版不新增两个远端间由第三个 Rank 发起的拷贝。

**单次拷贝。** 以 Rank 1 读取两块 DRAM 到本卡 HBM 为例。上层都使用
`HYBM_GLOBAL_HOST_TO_LOCAL_DEVICE`，区别在源地址归属。调用链如下。

```text
MemEntityDefault::CopyData → LocateAddrAndRank → HostComposeDataOp::DataCopy
  Rank 0 GVA → Rank 1 HBM
    → HostDataOpSDMA::DataCopy → TryTransformVa → CopyG2G → SubmitTasks
  Rank 2 GVA → Rank 1 HBM
    → DataOpDeviceRDMA::CopyGH2LD → SafeGet → CopyRDMA → ReadRemote
    → OpenDccTransportManager::Transfer → hcc_tunnel_submit → hcc_request_wait
```

[SDMA](../../src/hybm/csrc/data_operation/host/hybm_data_op_sdma.cpp) 使用本实体导入映射得到 DVA。
[RDMA](../../src/hybm/csrc/data_operation/host/hybm_data_op_device_rdma.cpp) 保留远端 GVA 用于 MR 范围匹配，
再由 `Transfer` 计算段内偏移。上述直传假设本地 HBM 已注册，未强制 swap。
未注册缓冲区继续遵守现有 swap 策略，swap 为零时返回错误，不自动改走 SDMA。
反向写回分别检查 SDMA 目的 DVA 和 OpenDCC 的 WRITE 目标范围。

**批量拷贝。** `MemEntityDefault::BatchCopyData` 已按 `(srcRank,dstRank)` 分组。
现有 `AllSupportSdma` 只看 `GetRank2RankOpType`，两个不同服务器的 A3 在第一槽仍会匹配 SDMA。
为避免整批误走 SDMA，在该函数遍历 `groupMap` 的循环内按实际首选算子判断，参考现有
`AllPreferDeviceUrma`。其余模式保留旧逻辑。

```cpp
if (entityTagInfo_->UseOpenDccLayers()) {
    ExtOptions group{p2pInfo.first, p2pInfo.second, options.stream, options.flags, {}};
    group.hostShmPolicy = options.hostShmPolicy;
    const auto ops = GetPrioritedDataOperators(group);
    if (ops.empty() || ops.front().first != HYBM_DOP_TYPE_SDMA) {
        return false;
    }
    continue;
}
```

全部选中 SDMA 才走整批快速路径，否则复用 `BatchDataCopyByGroup`。
例如 Rank 1 的源数组依次来自 `[0,2,0,3,2,0]`，预期 SDMA 接收索引 `[0,2,5]`，
Rank 2 的 RDMA 接收 `[1,4]`，Rank 3 的 RDMA 接收 `[3]`。
校验每个索引的长度、偏移和目标内容，不假设组间并行或固定迭代顺序。

### 3.9 技术选型、兼容性与安全

| 备选做法 | 取舍 |
| --- | --- |
| 继续纯 RDMA | 已有运行方式，保留为对照和回退路径，同机仍占用 QP |
| 仅两侧开启异构开关 | 同类 QP 都会跳过，不能据此获得 SDMA 地址映射，跨服务器 A3 也会失联 |
| 只把 `== DEVICE_RDMA` 改成位测试 | 无法解决子管理器校验、异构内存导入、无 QP 的 SDMA 状态或批量误选 |
| 两套独立 BM Entity | 各自选路简单，但应用需要维护两套地址和生命周期，偏离单池目标 |
| 本提案 | 保留单池和原算子，新增模板识别、每对 Rank 的选路和异构范围管理，需联合验证 |

外部输入在解析边界校验一次，包括层数上限、未知协议、Rank、Magic、描述符长度、范围和 provider。
失败记录 Entity ID、本端和对端 Rank、阶段、协议、大小及返回码。不得输出原始 MR Key、共享句柄、带凭据的 URL 或业务内存。
不改变控制通道认证、映射权限或已有错误码定义。不向公共头文件增加字段。
本次文档不改变程序行为。实施时同步 [BM C 接口](wiki/user_guide/api/bm_c_api.md)、
[BM Python 接口](wiki/user_guide/api/bm_python_api.md) 中的旧格式说明和
[运行配置](wiki/user_guide/basic_configuration/environment_variables.md)，补充模板约束、失败语义和回退步骤。

## 4. 风险、实施顺序与验证

### 4.1 建议拆分及回归范围

以下均为后续拟实施的提交边界。每步应带相应 UT，全部验证前不把模板作为生产配置发布。

| 步骤 | 主要修改 | 拟新增用例及关键断言 |
| --- | --- | --- |
| 1. 解析和拓扑 | `hybm_entity_tag_info.{h,cpp}`、`hybm_entity_default.cpp` | [Tag UT](../../test/ut/testcase/hybm/hybm_entity_tag_info_test.cpp) 覆盖空槽、层数不一致、真实 (0,0)、Host 无效值、首次创建和重新加入 |
| 2. 后端和身份 | `LoadExtendLibrary`、`OpenTransport`、`OpenDccTransportManager::GetPeerProvider` | [选择 UT](../../test/ut/testcase/openDCC/hcc/hcc_p2p_test.cpp) 保留 `HostRdmaAndMixedProtocolsLoadOriginalLibraries`，另测有模板时父掩码 6、子协议 4，错误 provider 必须失败 |
| 3. 双格式导入 | `hybm_entity_default.{h,cpp}`、`hybm_mem_common.h`、`hybm_vmm_based_segment.cpp` | [VMM UT](../../test/ut/testcase/hybm/mm/hybm_vmm_based_segment_test.cpp) 和 [ConnBased UT](../../test/ut/testcase/hybm/mm/hybm_conn_based_segment_test.cpp) 交叉构造 192 字节描述符，检查 GVA、Rank、长度、句柄调用次数和移除 |
| 4. 建链与状态 | `ConnectTransport`、`BuildRankProtocols`、`QueryDataLinkStates`、`CanReachDataOperators` | [Entity UT](../../test/ut/testcase/hybm/hybm_entity_default_test.cpp) 和 [Compose UT](../../test/ut/testcase/hybm/transport/protocol/compose/compose_transport_manager_test.cpp) 断言本地 SDMA 和仅元数据均不建 QP，只有前者数据可达 |
| 5. 拷贝分发 | `CacheRankProtocols`、`GetPrioritedDataOperators`、`AllSupportSdma` | [算子 UT](../../test/ut/testcase/hybm/data_operator/hybm_compose_data_op_test.cpp) 同机全 SDMA、跨机全 RDMA、混合批次、空缓存、断链和禁止回退 |
| 6. 集成 | 运行说明、样例参数和硬件记录 | 对照纯 OpenDCC，验证同机、跨机、退出重连和多轮扩容 |

建议为同一组 UT 添加双向断言，如下为测试骨架，fixture 中需准备可用共享映射、模拟的 RDMA 子管理器和导入信息。

```cpp
EXPECT_TRUE(compose->GetConnectedProtocols(1).empty());
EXPECT_TRUE(dramSegment->CheckSdmaReaches(1));
EXPECT_EQ(compose->GetConnectedProtocols(2), std::vector<uint32_t>{HYBM_DOP_TYPE_DEVICE_RDMA});
EXPECT_FALSE(dramSegment->CheckSdmaReaches(2));
```

同时统计 Rank 0 对 Rank 1 的 `hcc_tunnel_create` 调用为零，对 Rank 2 的
`HalMemImport` 调用为零。仅检查返回值或数据一致性无法证明选对了通路。
模拟 A3 同机映射失败、RDMA 子管理器未准备、格式不符、缺少非空 MR、重复 Join 和同号 Rank 重入。
检查失败后不会发布可达状态，重试能成功。退出后无新增未清理 VA、MR、QP。

### 4.2 建议验证命令

使用仓库现有脚本，先初始化 UT 依赖。示例只列后续执行计划，本提案未执行这些测试。
`run_ut.sh --fast` 首次构建或指纹改变会清理工作树的构建产物，建议在独立测试工作树运行。

```bash
git submodule update --recursive --init
export MF_UT_BUILD_TYPE=DEBUG
bash script/run_ut.sh --fast HybmEntityTagInfoTest
bash script/run_ut.sh --fast HybmEntityDefaultTest
bash script/run_ut.sh --fast HybmVmmBasedSegmentTest
bash script/run_ut.sh --fast HybmConnBasedSegmentTest
bash script/run_ut.sh --fast ComposeTransportManagerTest
bash script/run_ut.sh --fast HybmComposeDataOpTest
MF_HYBM_RDMA_USE_OPENDCC=0 bash script/run_opendcc_ut.sh 'OpenDccSelectionTest.*:HccP2pTest.*'
MF_HYBM_RDMA_USE_OPENDCC=1 bash script/run_opendcc_ut.sh 'OpenDccSelectionTest.*:HccP2pTest.*'
```

`run_opendcc_ut.sh` 只构建 `XPU_TYPE=NONE`。分层 DEVICE 选择、HAL 共享及实际跨端 DMA 还要在
`BUILD_OPENDCC=ON` 的 NPU 构建验证，不能把 Host mock 当作 A3 验证。需要宏的断言放入启用宏的目标。
运行期开关在进程内缓存，两组开关值分进程执行。两种构建命令分别在各自环境运行。

```bash
bash script/build_and_pack_run.sh --xpu_type NPU --build_opendcc ON
bash script/build_and_pack_run.sh --xpu_type NONE --build_opendcc ON
```

### 4.3 真机验收和性能对照

1. 在同机两张 A3 和两台 CX7 上按第 2 节布置四 Rank。保存代码版本、CANN、驱动、固件、网卡、CPU/NUMA 绑定、
   GVA 模式、内存大小及相关开关。先运行无 Tag 的纯 RDMA 对照，随后只替换第 3.1 节配置。
2. 每个贡献端 DRAM 按 `(rank, blockIndex, offset)` 填不同内容，Rank 1 使用注册的 HBM 缓冲区。
   对每一对端跑读取和反向写回，验证全部字节与两侧保护区。重复第 3.8 节混合批次，包含非零偏移、
   首尾边界及跨界拒绝。对鲲鹏同类尝试拷贝必须失败且不产生数据请求。
3. 采集每对 Rank 的路径、SDMA 提交数、OpenDCC READ/WRITE 数、QP 增量及 CX7 端口流量。
   单独运行同机流量时目标是同机数据 QP 和 OpenDCC 数据提交均为零。跨机流量须同时有
   对应 Tunnel 完成记录和网卡流量增量。不要把控制面 TCP 字节计为 KV 数据。
4. 重复 Join、空贡献后扩容、断链、同 Rank 重入和销毁。增加另一服务器 A3，覆盖同超节点跨服务器及未知拓扑，
   验证双方均走 RDMA。实测 GVA 记录、HAL 句柄、QP 和 MR 最终回到对照基线。
5. 建议固定 4 KiB、1 MiB、64 MiB 三档传输总量，单次与批量分开，每档预热 10 次、测量 100 次，
   分别报告有效 GiB/s、P50/P99 时延和建链耗时。功能目标为零错拷、零保护区破坏、零错误通路。
   同机性能收益和跨机回退阈值待实测确定，当前没有混合方案的性能结论。

### 4.4 回滚

部署前保留相同拓扑和相同数据集的纯 RDMA 配置。若 VMM、MR 注册、选路或性能不满足需求，
停止新请求，等待在途拷贝结束，释放各 Rank 的 BM Entity，全部进程清空 `tag_op_info` 后重启。
保留 `MF_HYBM_RDMA_USE_OPENDCC=1`，A3 保持 `MF_OPENDCC_HETEROGENEOUS_ONLY=0`，
鲲鹏保持 1。核对 A3 同机 QP 恢复、所有预期 DRAM 段可读写。若已使用不同实现版本，统一回到原配套版本。
本次只提交文档，无运行时迁移。

## 5. 现有实现依据

- [现有 A3/CX7 集成记录](opendcc_r_npu_roce.md) 提供纯 RDMA 基线和异构控制面的使用方式。记录中的同机 RDMA 成绩不能作为 SDMA 实测结果。
- [HybmEntityTagInfo](../../src/hybm/csrc/entity/hybm_entity_tag_info.cpp) 已提供按槽位匹配和拓扑过滤。
  [ComposeTransportManager](../../src/hybm/csrc/transport/protocol/compose/compose_transport_manager.cpp) 负责传输连接。
  [HostComposeDataOp](../../src/hybm/csrc/data_operation/host/hybm_compose_data_op.cpp) 已支持多算子分发。
- 本提案不引入额外通信库，不修改 HCC 对外接口，不要求其他业务接入新模板。

## 6. 实施前仍需确认

1. A3 目标驱动及页规格下，VMM 分配的同一块 Host DRAM 能否同时导出句柄、被对端 SDMA 访问并完成 OpenDCC 注册。
   建议先用两张卡和一台 CX7 做一块 DRAM 的最小双通路验证，再实施全池集成。
2. 当前目标环境中的物理拓扑 ID 是否跨服务器唯一、跨进程一致。若不同物理机也可能报告相同有效二元组，
   同机判断必须补充独立机器身份验证，未确认前保持纯 RDMA。
3. 在零贡献 Rank 与仅元数据 Rank 同时存在时，确认业务对数据链路查询和控制面存活检测的要求，
   避免将预期的数据不可达判成节点失联。确认后补充 GroupManager 集成测试。
4. 确认是否已有用户在 OpenDCC 开关开启时使用这两种精确模板。如果存在语义冲突，再评估单独的显式启用参数。
