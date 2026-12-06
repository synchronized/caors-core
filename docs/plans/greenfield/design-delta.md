---
document_id: caors.greenfield.design-delta
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 实质性设计差异与取舍

## 1. 比较边界

基于 v0.05 候选文档及此前 0.9.0 架构审查经验；本轮没有重新扫描 0.9.0 源码。下表是待核实的设计差异，不是已验证的功能缺失清单。契约强化可能已部分存在于旧实现。目录和命名空间迁移不计为行为收益。

| 领域 | 候选变化 | 类型 | 收益与代价 | 验证 |
|---|---|---|---|---|
| Identity | 模块 token + 显式共享登记 | 机制调整 | 避免名称误合并；增加登记与模块域复杂度；对照名称驻留/RTTI | P03 |
| Identity | 驻留预算、完整字节比较 | 契约强化 | 限制增长；引入失败路径 | P19 |
| Core | 不新增 unique_ptr；完整对象与视图分离 | 抽象收口 | 减少重复；擦除描述可能增大 | P14 |
| Core | SBO 限制 noexcept move；冻结消除可写别名 | 契约强化 | 安全移动与不可变；可能增加堆分配/复制 | P14 |
| Memory | 独立 bootstrap、跟踪失败回滚 | 机制强化 | 避免递归；独立后端维护成本 | P01 |
| Memory | checkpoint、virtual arena、budget ticket | 候选能力 | 临时分配与预算控制；生命周期与平台复杂度 | P11/P13 |
| Containers | 嵌套传播、checked_swap | 契约强化 | 分配归属准确；模板与兼容性成本 | P02 |
| Containers | slot_map 域及 generation 退休 | 候选能力 | 失效检测；句柄尺寸与容量成本 | P13 |
| Platform | VM、拓扑、线程能力 | 候选扩展 | 引擎底层控制；平台适配成本 | P11 |
| Data | 保留 f32/f64、特殊浮点与 Tagged；明确逻辑相等及路径 | 保留与契约补齐 | 无损表达；格式复杂度 | P12 |
| Data | Patch 事务、深度与计算预算 | 契约强化 | 失败原子性；临时存储成本 | P12 |
| Execution | 拒绝归还，关闭后排空已接纳工作 | 契约强化 | 所有权清晰；结果类型与状态机成本 | P05 |
| Async | reserve_continuation() | 沿用已复核的预约机制，续体容量默认按需增长 | 防止续体丢失；容量、关闭与调度复杂度；对照 drain/完成通道 | P05 |
| Jobs | DAG 失败传播、scratch 寿命 | 契约强化 | 可预测收口；状态与同步开销 | P16 |
| Events | 重入、订阅快照、批次规则 | 契约强化 | 可预测分发；快照成本 | P15 |
| Meta | Registry 与 DLL lease 分离 | 生命周期强化 | 避免卸载后调用；凭证成本；对照宿主静止期 | P04/P17 |
| Serialization | 无损 profile、事务恢复 | 行为规范 | 避免隐式丢失；标签格式及临时对象成本 | P12/P17 |
| Math | 统一坐标与 checked 接口 | 契约选择 | 跨系统一致；转换及兼容成本 | P18 |
| Diagnostics | 独立观测系统 | 新候选子系统 | 可观测性；缓冲与事件成本 | P15 |
| Build | 独立消费与唯一 Runtime | 构建机制 | 依赖可验证；CMake 复杂度 | P00 |

## 2. 明确保留的理念

PMR、固定默认资源、remove_cvref、GUID 持久身份、驻留名称、不可变 Value、Path/Patch/Diff、显式注册、冻结 Registry、Serialization Plan、Execution/Async/Jobs 分离、Integration、宿主控制对象及插件、GLM。保留理念不等于保证接口或实现一致。

## 3. 决策原则

优先验证 P0 机制是否值得其复杂度；不以新颖性作为收益。若原方案满足相同安全契约且成本更低，应建议保留原方案。P1 行为选择需用户确认；P2 扩展按真实引擎需求决定。后续 Codex 对照源码时补充 commit、文件/行号、实测证据和 ADR，明确新增、保留、强化或回退。当前无实测性能结论。

### v0.07 纠偏
Capability GUID+版本候选撤回，保留 type_id 查询（ADR-002）；Data 与 Async 的现有行为来自用户源码审查反馈，尚未独立核实 commit，不能算作新增功能。
