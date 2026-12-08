---
document_id: caors.greenfield.prototype-validation-plan
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 技术原型验证计划

## 1. 范围与决策门

依据[一致性审查](consistency-review.md) R01–R17、[全局契约](contracts.md)及各模块设计。原型是隔离的最小可执行实验，不是生产实现；所有实验初始状态 not_run。P0 全部获得证据并经用户确认后才允许冻结设计；P1 在相关模块实施前解决或明确延期；P2 按需求立项。不得以编译成功代替行为验证。

## 2. P0 原型目录与依赖

| ID | 对应审查 | 前置 | 目标 |
|---|---|---|---|
| P00 | R12 | 无 | CMake 组件、单一 Runtime、GLM 隔离 |
| P01 | R13/R01 | P00 | Bootstrap 与重入 |
| P02 | R09 | P01 | allocator 传播 |
| P03 | R03/R16 | P00/P01 | 原生类型身份 |
| P04 | R08 | P00/P03 | DLL 代码寿命 |
| P05 | R05/R17 | P00 | 续体预约及关闭 |

P05 可并行；P00 先建立最小构建脚手架，再随其他实验补充消费测试。前置表示证据依赖，不代表必须先实现整个模块。

## 3. P0 实验卡

### P00 构建及链接隔离

- 假设：独立逻辑 target 可以与唯一共享 Runtime 共存；Math 的 GLM 不传播到 Base、Memory、Data 消费者。
- 实验：构造最小 Base/Platform/Memory/Identity/Math facade、宿主及两个共享库；分别配置单组件消费、聚合消费、安装后外部消费；记录 include 路径、编译命令、链接映射及动态依赖。分别验证 static 单宿主和 shared 多模块拓扑。
- 反例：插件静态链接第二份 Runtime；公共头误引 GLM；私有依赖被 facade 隐藏；故意加入禁止边并确认检查失败。
- 通过：共享拓扑中宿主及插件观察同一默认资源和身份域；非 Math 消费者不需要 GLM 头；非法边被拒绝；安装消费成功。静态多副本不得宣称共享身份。
- 替代：单二进制加独立编译检查；显式导入 Runtime C ABI；记录裁剪能力与复杂度。

### P01 Bootstrap / Tracking

原型已通过，见 [P01 验收记录](../../records/2026-12-06-greenfield-p01.md)。

- 假设：独立元数据后端能避免默认堆初始化、跟踪表扩容和 observer 回调递归。
- 实验：独立进程内替换 global new，分别构造正常后端与回调 CAORS 的后端；并发首次访问；注入第 N 次分配失败；跟踪表扩容、标签耗尽、observer 再分配、注销后回调。
- 记录：调用深度、锁等待、分配/释放配对、元数据字节、失败后记录表、observer 丢弃计数。
- 通过：无死锁、无无限递归、无半发布状态；失败回滚符合 MEM-02/05/06/08；不在内部锁中调用外部回调；宿主显式委托时，载荷与元数据通过独立后端完成分配及配对释放。超时是失败证据而非通过。
- 对照：标准 new_delete_resource、独立 OS 后端；分别报告常态开销与元数据成本。

### P02 allocator 与嵌套容器

[同体系传播原型](../../records/2026-12-06-greenfield-p02.md)已通过。

- 假设：候选 allocator 可满足 v0.04 传播契约且不必重写 STL。
- 实验：两个不等价资源 A/B、两个可互相释放的等价资源；vector<string>、map 的 pair、move-only 元素、small_vector；普通/显式资源复制构造、移动构造、复制/移动赋值、等价资源 swap、不等价资源在交换前比较分配器、扩容异常。
- 通过：所有分配均由期望资源记录，嵌套 string 与 pair 构造传播正确；跨资源移动不错误接管；释放字节与对齐匹配；失败满足声明保证。禁止直接执行不等价 allocator 的标准 swap（UB）。
- 对照：std::pmr::polymorphic_allocator 与候选 allocator；如需要 scoped allocator 或自定义 construct，说明对标准兼容性及 ABI 的影响。

### P03 原生类型身份

[模块域及共享登记原型](../../records/2026-12-06-greenfield-p03.md)已通过身份机制与基础标量接入验证，包括固定宽度整数、别名去重与插件重载。

- 假设：模块域 token + 显式共享登记可避免同名误合并且支持真实跨库共享类型。
- 实验：宿主和两个 DLL/SO，共享头类型、各自匿名命名空间类型、同名内部类型、cv/ref、指针与 pointee const、void；显式登记冲突，包括先取私有编号再补登记，核对旧编号及其他类型登记；卸载重载和地址复用；并发首次查询；不同可见性及 LTO 配置。
- 通过：模块内归一化正确；未登记类型不错误合并；显式登记的共同类型 ID 一致；冲突拒绝；旧 ID 不复用；不以 GUID 或名称证明 ABI 等价。禁止构造违反 ODR 的程序并把其结果当作正确性证据。
- 对照：0.9.0 名称驻留方案（须先读源码确认）、RTTI、宿主显式 token；测首次及热查询、登记成本、模板使用复杂度。若新方案收益不足，提出回退 ADR。

P03 补充：宿主与 DLL 对共享 capability<T>() 查询一致，局部同名能力不误合并；缺失与重复登记诊断。

### P04 DLL Lease / 卸载

- 假设：Registry generation 与代码寿命可分别约束，且宿主能在无全局插件管理器时安全卸载。
- 实验：插件提供 erased_storage ops、owned_object deleter、PMR 虚表、Meta descriptor、Plan、事件回调及任务闭包；宿主保留旧代，尝试卸载；逐项释放；重复加载。
- 通过：任何在途调用或存活代码凭证阻止卸载；最后凭证释放后可卸载；无卸载后调用、错误释放或死锁；失败有明确诊断。危险负例用模拟屏障或隔离子进程，不在正常测试中执行已卸载函数。
- 对照：宿主显式静止期屏障与引用计数 lease；记录引用成本、泄漏导致无法卸载的诊断、资源析构次序。

### P05 Async 续体预约（现有实现基线）

- 基线：先固定 0.9.0 commit，核实 reserve_continuation() 及实现；若反馈与源码不符记录差异。
- P05-A：使用 barrier 确保先预约并启动、普通队列满、进入 Closing/Drain、操作完成、兑现预约、恢复一次、排空并 Closed；记录线程/执行器身份、恢复次数、未完成预约及帧计数。另外覆盖场景关闭接纳、共享等待撤回与结果先交付两种顺序，以及运行中脚本收到取消后到达检查点的过程。
- 假设：预约可保证已启动操作的续体不会被关闭静默丢弃，且不会引入不可接受的复杂度。
- 实验：最小 manual executor 与固定 worker executor；受控 barrier 枚举 reserve/submit/complete/cancel/close/drain 交错；队列满、帧 OOM、producer 消失、scope join、timer 到期；单线程 pump；随机种子压力测试。
- 通过：每个接受操作唯一终态；P05-A 续体恰好恢复一次且满足线程约束；拒绝不消费工作；已使用的预约恰好兑现一次，放弃的许可归还；无悬挂帧、死锁、提前释放；关闭后不接纳新工作；单线程不阻塞自身。
- 对照：预约、宿主强制 drain、独立完成通道；比较队列容量占用、额外分配、原子操作、尾延迟。若预约不可行，必须修订 Execution/Async/Integration 契约而非偷偷切线程。

## 4. P1/P2 验证矩阵

| ID | 范围 | 场景与通过条件 |
|---|---|---|
| P10 | R10 Result | 注入跨态构造异常；活动分支始终有效，或编译期拒绝不满足约束的类型 |
| P11 | R11 VM | reserve/commit/decommit 部分失败；记录真实页状态，释放配对；不支持平台显式降级 |
| P12 | R06/R14/R15 Data | 类型敏感比较、f32/f64、负零、NaN/Inf 逻辑相等与 hash、Tagged payload Patch 的标签匹配与失配（见 [V-D05](data-math.md#tagged-与浮点验收adr-001)）、V-D04/V-S06、深树释放、Patch 失败原子性；golden wire 往返或明确拒绝 |
| P13 | Slot Map / Pool | 域错配、generation 耗尽、过对齐、slab 回收、OOM；无旧句柄复活或错误释放 |
| P14 | Core | 多重继承地址调整、SBO/堆、move-only、冻结别名；完整对象仅析构一次 |
| P15 | Events/Diagnostics | 回调重入、注销、批次、队列满、observer 丢弃；符合订阅快照与无锁内回调契约 |
| P16 | Jobs | DAG 环、重复边、失败传播、可见性、scratch 生命周期；计数收口且无自等待 |
| P17 | Meta/Serialization | 冻结失败、旧代、const 借用、离线格式、迁移、事务恢复；无错误类型调用或隐式丢失 |
| P18 | Math/Integration | golden 坐标、投影、四元数、traits ODR、单适配器消费；逻辑分量编码一致 |
| P19 | Identity | GUID golden、熵失败、驻留碰撞与预算、并发地址稳定 |
| P20 | P2 | stable_vector、work stealing、Binary、动态 observer 注销；真实需求及基准支持才进入范围 |

## 5. 环境、证据与性能

建议最低矩阵 Linux GCC/Clang、Windows MSVC；macOS Clang 与 Emscripten 按目标支持验证，未具备环境标 blocked，不得宣称通过。Debug/Release；ASan/UBSan、TSan 分开运行（按工具链支持）；跨 DLL 在真实动态链接环境测试。记录编译器/标准库/架构/构建选项/commit/命令/随机种子/日志路径。每项有正常、边界、失败注入、负例；并发使用确定性 barrier 加压力测试，不用 sleep 代替同步。

性能报告记录机器、负载、预热、样本量、重复次数、p50/p95/p99、吞吐、分配次数及峰值内存。以 STL/PMR、可比 0.9.0 实现及候选方案同条件比较；无真实预算前不设虚构阈值。正确性失败不能用性能抵消。

## 6. 交付模板

每个 Pxx 输出：假设、关联契约、源码与复现命令、环境、测试矩阵、实际结果、反例、基准、限制、替代方案、建议 ADR、状态（not_run/pass/fail/blocked）。pass 仅指列出的实验条件通过；用户确认前不改变 design_status。原型代码置于独立工作树或用户授权的实验目录；不进入生产模块。当前执行状态与证据见[开发计划](../greenfield-architecture.md)。
