---
document_id: caors.foundation.consolidated.caors-architecture-design
version: "0.12"
design_status: accepted_target
implementation_status: not_started
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-11-30
source_documents: 4
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Caors Architecture Design — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：CAORS 的定位、需求、八逻辑模块及单物理 Runtime、ABI、Generation、架构决策。

## 阅读导航

1. [需求与非目标](#专题-01需求与非目标) — `caors-requirements-v0.02.md`
2. [总体架构与设计决策](#专题-02总体架构与设计决策) — `caors-architecture-v0.02.md`
3. [已接受决策汇编](#专题-03已接受决策汇编) — `caors-decisions-v0.02.md`
4. [Runtime ABI 与 Registry Generation](#专题-04runtime-abi-与-registry-generation) — `caors-runtime-abi-v0.01.md`

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。


---

## 专题 01：需求与非目标

*来源：`caors-requirements-v0.02.md`，保留原始决策编号与验收条件。*

## 基础需求 CR01–CR14

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

| ID | 需求 |
|---|---|
| CR01 | 游戏需求驱动、独立 C++ 基础设施；不依赖 Gneiss/Granit，不追求最大通用性，允许 Alpha 破坏性变更。 |
| CR02 | C++20、CMake、Windows/Linux/Web；macOS 目标；MSVC/Clang/GCC 验证；Native 多线程、Web 单线程基线；异常允许，RTTI 非强制。 |
| CR03 | 少量语义清晰类型，限制复制/移动/构造；不包装所有 STL，不引入假想 policy。 |
| CR04 | 明确所有权、地址稳定、借用失效、线程、异常、DLL 和资源寿命。 |
| CR05 | 统一堆、PMR、非拥有 allocator、Tag、临时资源；不接管全局 new/delete。 |
| CR06 | 原生身份、诊断名、持久 GUID、领域 Handle 分离。 |
| CR07 | 非侵入 Meta，显式 Registry、属性/方法、Capability、构造和稳定逻辑字段名称。 |
| CR08 | 独立不可变 Value、Path/Patch/Diff、稳定逻辑字段名称及序列元素身份。 |
| CR09 | 从 Native Meta/Serialization 导出无原生代码 Data Schema；具体契约待 R07。 |
| CR10 | Execution、Async、Jobs 分离，宿主控制调度策略。 |
| CR11 | GLM 及统一数学约定，几何与 TRS；迁移契约见 Math 专题。 |
| CR12 | 单 Runtime、Static/Shared、受控 C++ ABI，首版不任意卸载 DLL。 |
| CR13 | 衡量分配、峰值内存、尾延迟、缓存、竞争、WASM 体积和编译时间。 |
| CR14 | 契约测试、异常、取消竞争、跨 DLL、Native/Web、关闭及 Benchmark。 |

非目标：资源/资产/IO/VFS、ECS、游戏时钟、全局业务服务、任意第三方稳定 C++ ABI、任意运行期插件卸载。

CR06/07/08 勘误：无 property_id 或 Property GUID；字段持久化稳定名称，类型 GUID 与序列元素 GUID 保留。

---

## 专题 02：总体架构与设计决策

*来源：`caors-architecture-v0.02.md`，保留原始决策编号与验收条件。*

## 总体架构与决策 CA01–CA70

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

### 模块与依赖
Base 无 CAORS 上层依赖；Core→Base；Math→Base+GLM；Meta→Core/Base；Serialization→Meta/Core；Execution→Core/Base；Async 与 Jobs 各自→Execution/Core，互不依赖。Math 适配由上层组合，不反向依赖 Meta。保留 `caors::caors` 单物理库；逻辑模块不等于 DLL。Gneiss 负责 IO/VFS/Asset、World/ECS、Application、Render、Editor、领域策略；Granit 独立。

### 决策分组（历史编号保留，组内为语义归纳）
- CA01–12：独立、游戏需求驱动、所有权优先、少量语义类型、真实需求驱动扩展、性能不破坏契约、无重复实现、Alpha 可破坏变更。
- CA13–28：Memory 继承 Gneiss 目标；Objects 拆除，Core 保留 ownership/handle；同步订阅归 Core，Events 保留按类型排队的 dispatcher；Math GLM；Schema 归 Serialization；不恢复 Resources/Assets/IO；八逻辑模块。
- CA29–42：逻辑/物理分离、单 Runtime、Static/Shared、统一身份池与 TLS、显式服务、受控 ABI、不承诺跨编译器协程 ABI、不任意卸载、不普遍引入 lease、内存与代码寿命分离、Web static、跨进程值协议。
- CA43–54：允许 Gameplay DLL；启动加载及统一注册入口；冻结后不可修改；新 Registry Generation；不保留核心 Layer/Detach/Call Guard；模块保持加载至退出；未来宿主级管理；不承诺第三方 ABI；Lua 独立。
- CA55–70：Tasks 拆分；Callable→Core；Execution/Async/Jobs→CAORS；互不反向依赖；宿主创建实例；帧/模拟/ECS 调度→Gneiss；IO/VFS 留 Gneiss；Async 不依赖 IO，提供外部 completion；共享字节→Core；不新建 IO 仓库；裁剪不改变公共语义；不恢复 Resources/Assets。

### 执行边界
Execution 负责队列、TLS、线程、背压和 drain；Async 负责 lazy move-only 单消费者 task、join/shared operation、scope、取消、可靠外部 completion；Jobs 负责同步 CPU DAG/barrier，不允许普通 job 挂起或任意 worker 阻塞等待。Gneiss 决定 Game/Render executor、next_frame、fixed tick、World scope、领域调度。具体 API 待 R08–10。

### Registry
Frozen Registry + Generation 已选择。新 Registry 完整构建验证，旧使用者继续旧 Registry，不自动切换 World。宿主保证代码寿命；若 registry_ref 可独立存活，未来 lease 必须进入真实控制块。首版不提供运行期卸载。

### R04/R05 补充
Math 与 Core Value 专题已归档。R06-07A：属性使用稳定逻辑名称，不引入 property_id 或 Property GUID；Meta 驻留名称，Core 拥有名称。

---

## 专题 03：已接受决策汇编

*来源：`caors-decisions-v0.02.md`，保留原始决策编号与验收条件。*

## 已接受架构决策汇编

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

本文件为 Project 中 ADR 汇编，导入仓库时拆为 ADR-NNN-topic.md；固定基准树未见 docs/decisions，导入时重新检查编号。

| 候选 ADR | 决策 | 替代与后果 |
|---|---|---|
| Foundation scope | 游戏驱动独立基础设施 | 不追求 Boost 式通用性 |
| Module boundaries | 八模块，IO/VFS 留 Gneiss | 避免底座膨胀；Tasks 拆分 |
| Runtime ABI | 单 Runtime Static/Shared | 不拆多 DLL；受控 ABI |
| Registry generations | Frozen + Generation | 不保留动态 Layer；宿主保活 DLL |
| Native identity | 进程内统一取号 | 跨 DLL 命名类型的 ODR 和 ABI 约束见 [Base 设计](base.md) |
| Memory contract | 标准 PMR、固定默认、非传播 allocator | 替换自定义 Resource；迁移旧调用者 |
| Ownership | 稳定 owner 与 SBO 分离 | 不支持任意 adopt/release |
| Execution model | Execution/Async/Jobs 分离 | 不统一为一种 Task；IO 外部 completion |

| Immutable Value | 13 kinds、不可变共享、严格 Patch/Diff | 原生 Meta 分离，Prefab Override 归 Gneiss |
| Stable property names | 删除 property_id，不引入字段 GUID | R06-07A；逻辑名称改动需迁移 |
| Math | GLM alias、统一数学约定 | 自研基础类型替换，几何复用 |

候选实现仍待验证。

---

## 专题 04：Runtime ABI 与 Registry Generation

*来源：`caors-runtime-abi-v0.01.md`，保留原始决策编号与验收条件。*

## Runtime ABI 与 Registry Generation

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

CA29–54。保留 caors::caors、CAORS_LIBRARY_TYPE=AUTO/STATIC/SHARED；单物理库、八逻辑模块。互操作模块必须同 Runtime、同兼容编译器/标准库/CRT/异常/RTTI/布局/GLM/公共配置；不承诺跨版本或跨编译器 ABI。完全隔离 Runtime 只交换 GUID 字节、UTF-8、序列化协议。Web static 基线。统一 Runtime 导出身份池、default resource、tracking、execution TLS；模板缓存可各模块存在但进入统一登记。显式 Registry/Executor/Async/Jobs 实例，无全局业务 singleton。基础池惰性初始化并保持进程寿命，不依赖静态析构顺序。

允许静态/普通动态链接/启动时动态加载 Gameplay，统一显式注册入口；冻结 Registry 不原地修改。新 Generation 独立完整构建验证，旧使用者不自动切换。第一版模块保持加载至宿主退出；核心不维护 Layer/Detach/Call Guard，不普遍增加 lease。未来宿主负责模块 scope、线程、对象、callback、resource、registry/plan 的代码寿命；若 registry_ref 独立存活，lease 必须在真正控制块。Dynamic Library 仅 OS RAII。跨 DLL coroutine resume/destroy、callable ops、析构、allocator vtable 都需要代码存活。关闭先停止 admission，交错取消/drain Async/Jobs/IO producers，清理对象/回调/结果/Registry/resource，executor 最后停止（按依赖交错），确认无代码引用后才卸载。禁止强制销毁运行中任务。

未来热重载：关闭入口、排空、捕获稳定数据、加载新 DLL、构建新 registry、重建对象、切换环境、销毁旧环境、证明无代码引用再卸载；不是首版承诺。

---

## 来源与实施说明

- `caors-requirements-v0.02.md`：需求与非目标
- `caors-architecture-v0.02.md`：总体架构与设计决策
- `caors-decisions-v0.02.md`：已接受决策汇编
- `caors-runtime-abi-v0.01.md`：Runtime ABI 与 Registry Generation

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。


## v0.11 现行补充
R08–10 已确认主体设计，见 [caors-execution-async-jobs-design](execution-async-jobs.md)。Async 必须显式 runtime（D01=B），非全局、借用 executor；Async/Jobs 相互独立，宿主可共享或隔离 pool。此前待设计表述为历史。


## v0.12 最终设计状态
R00–R13 主体目标设计已归档，D06=A（验收后发布 v0.9.0，稳定后 v1.0）、D07=A（不维护旧 API 兼容层，Gneiss 统一迁移）。下一步 M00 源码审计与各模块 P0 原型，见 [Development Plan](migration-and-validation.md)。目标契约已确认不等于 ABI/API 签名冻结或实现通过。
