---
document_id: caors.foundation.consolidated.caors-development-plan
version: "0.12"
design_status: accepted_target
implementation_status: not_started
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-11-30
source_documents: 2
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Caors Development Plan — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：设计/实施/验收状态、重构迁移与技术原型；包含固定源码基线的当前状态摘要。

## 阅读导航

1. [路线图与迁移](#专题-01路线图与迁移) — `caors-roadmap-v0.08.md`
2. [验收矩阵与未决事项](#专题-02验收矩阵与未决事项) — `caors-validation-v0.08.md`

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。

## 当前源码基线：caors-core v0.8.0 / ee680d5e

**来源**：[仓库 README](https://github.com/synchronized/caors-core/blob/ee680d5e4bd2468e67cc7f8834d066513f3e0032/README.md)、[文档中心](https://github.com/synchronized/caors-core/blob/ee680d5e4bd2468e67cc7f8834d066513f3e0032/docs/README.md)、[API 稳定性](https://github.com/synchronized/caors-core/blob/ee680d5e4bd2468e67cc7f8834d066513f3e0032/docs/reference/api-stability.md) 和 [CMakeLists.txt](https://github.com/synchronized/caors-core/blob/ee680d5e4bd2468e67cc7f8834d066513f3e0032/CMakeLists.txt)。

- 当前仓库已有 Core、Memory、Math、Events、Tasks、Meta、Objects、Plugins、Serialization（JSON / MessagePack 等）与测试及示例；**这些既有模块不等同于 v0.10 新设计已经实现**。
- Core 具备字符串名、GUID、结果、容器等既有设施；Memory 存在资源和分配器；Meta 存在 instance/value/any 等旧接口，重构计划拟删或替换其中一部分。
- 当前 Tasks 已有协程等待和 MessagePack 已有实现，不应被标记为从未实现。资源、资产和 IO 已退出 CAORS 底座，属历史迁移范围。
- CMake `CAORS_LIBRARY_TYPE` 支持 `AUTO/STATIC/SHARED`。现有 Reference 是已实现 API 权威；本项目合并文档是未来重构目标，不得替代 Reference。
- 此为固定提交的抽样基线摘要，**不是完整逐 API、逐头文件审计**；旧计划索引曾引用的 `current-state.md` 在该提交中不存在。需要正式迁移时，继续对照公共头、实现、测试和原旧文档进行 RETAIN/REFACTOR/REPLACE/MOVE/REMOVE/DEFER/ADD 审核。


---

## 专题 01：路线图与迁移

*来源：`caors-roadmap-v0.08.md`，保留原始决策编号与验收条件。*

## 重构路线与迁移

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

| 阶段 | 范围 | 状态 |
|---|---|---|
| R00/R00A | 需求、边界、现状 | 已讨论/初审 |
| R01 | Base/Identity | 已讨论，身份原型待验证 |
| R02 | Memory/Container | 已讨论 |
| R03 | Core | 已讨论 |
| R04 | Math/GLM | 已归档 |
| R05 | Value/Patch | 已归档 |
| R06A | Meta Registry | 已归档 |
| R06B–D | Any / Property / Method | 已归档 |
| R06E | Capability MC01–30 | 已归档 |
| R06F | Registration DSL / Metadata | 已归档 |
| R07A | Authorization / Strategy / Plan Set | 已归档 |
| R07B–C | 执行、构造、Codec | 已归档 |
| R07D–F | 格式、Schema、迁移 | 设计已归档；实施/验收未开始 |
| R08–10 | Execution/Async/Jobs | 设计已归档 |
| R11 | 迁移与清理 | 设计已归档；M00 审计待执行 |
| R12 | ABI/平台/性能 | 验收计划已归档；未执行 |
| R13 | Gneiss 接入 | 设计已归档；待实施 |

实施按依赖小批推进：Base/Memory→Core→Value→Meta→Serialization；Math 可并行；Execution→Async/Jobs 可独立推进。保留现有构建/测试/benchmark。每批先读实际源码与旧计划，分类 RETAIN/REFACTOR/REPLACE/MOVE/REMOVE/DEFER/ADD，先替代再迁移再删除。公共契约冲突须记录并确认，不为编译擅改。Alpha 不维护两套长期语义。分支按 AGENTS，未授权不直接 main。计划更新状态，实际验收写 records，已验证行为回写 reference/concepts；发布目标见 D06；不得提前发布。


### 现行进度
R06A–F 已归档；整体审查见 [Meta Review](meta.md)，覆盖审计与实现待完成。Meta 内部 M0–M8 保留为局部编号；全局实施顺序见下文 M00–M09。

R07A Root/查询修订及 R07B–C 已归档，未实施。

---

## 专题 02：验收矩阵与未决事项

*来源：`caors-validation-v0.08.md`，保留原始决策编号与验收条件。*

## 验收与未决事项

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

全部为计划，未运行测试。BT01–17：Result 分支/异常、GUID v4/v5、Type ID cv/ref/隔离/跨 DLL/匿名限制、StringName 并发/跨 DLL/不驻留查询、对齐、跨 DLL 分配、allocator、Static/Shared、Web、退出。MT01–20：过度对齐/溢出/构造异常/跨线程/跨 DLL、传播/不等价移动/pair、tag 等价、Arena 多块/marker/reset/release/外部块、固定容量、tracking 递归/重复、透明查找、small_vector、Native/WASM、ABI。CT01–22：SBO/heap/不可移动/异常/对齐、稳定地址/多继承/真实析构、move-only callable/跨 DLL、delegate、handle、signal 自断/嵌套/新增/销毁/异常、slice/freeze、budget 并发/寿命、DLL symbol、随机复现。

P0 原型：同一 ODR 类型跨 DLL 的 TypeID 一致性、跨 DLL Capability、PMR 与 allocator 嵌套、Header/Tag 释放、静态退出。后续跨 DLL coroutine 创建/恢复/取消/destroy、TLS、job、异常及 drain。Windows MSVC/Clang、Linux GCC/Clang、Emscripten 单线程；macOS 目标待环境。ASan 等适用检查。性能固定环境比较分配次数、峰值、尾延迟、竞争、WASM 体积、编译时间；不以 CI 耗时替代正式 benchmark。

未决：expected 依赖、Header 布局、tracking 默认、SBO 容量、flat hash、signal 嵌套可见性/稳定存储、具体 ABI 配置。均需原型/测试，不视为验收通过。

R04 Math 验收见 math；R05 VT01–20 见 value。增加稳定名称、无 property_id、未知字段不驻留及旧矩阵布局迁移验证。

### Registry
MRT01–18 详见 [Meta Registry](meta.md) 验收章节；未运行。

### Meta 值访问与调用
MAT01–08、MVT01–18、MIT01–18 见 [Any](meta.md)、[Value Ref](meta.md)、[Method](meta.md)。未运行；重点验证 SBO 地址、引用返回、参数消费及跨 DLL。

### Capability
MCT01–25 及组织规则编译探针见 [Capability](meta.md)，未运行。


### R06 Review / Registration
MDT01–20 见 [Registration](meta.md)。MRV01–12 见 [Review](meta.md)。新增递归 Descriptor、子 Builder Resource、移动权限降级、临时参数引用拒绝、深层不可变、多态 thunk、跨 TU/DLL 原型；均未运行。

### Serialization R07A
SAT01–20 见 [Serialization Plan](serialization.md)；未运行。

### R07B–C
SBT01–28、SCT01–18 见 [执行](serialization.md)、[Codec](serialization.md)。新增 Root 收集隔离、重复 root 操作合并、查询上下文、无隐式编译、构造 slot 原型。全部未运行。

---

## 来源与实施说明

- `caors-roadmap-v0.08.md`：路线图与迁移
- `caors-validation-v0.08.md`：验收矩阵与未决事项

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。


## v0.10 阶段验收补充（全部未运行）

| ID | 验收目标 |
|---|---|
| SDT01 | Reader 重复访问、乱序字段、借用寿命与缺失/null 区分 |
| SDT02 | Writer 单根、准确计数、重复字段/键/身份拒绝、失败不交付 Value |
| SDT03 | Value/JSON/MessagePack 两种 profile 逻辑往返，64 位整数、浮点、GUID、binary、空 identified、tag |
| SDT04 | 独立信封与业务 `$type` 等字段无冲突；未知字段 reject/ignore |
| SDT05 | Format/Execution limits、溢出、非法 UTF-8、错误拥有及路径 |
| SDT06 | Plan-only API、Codec 共享预算、无隐式编译/全局 context |
| SET01 | Schema 独立导出/构建/持久化、递归与非法链接、无 native 依赖 |
| SET02 | required、tag、enum、map、sequence、opaque 不完整验证 |
| SET03 | guided format 源 Schema、依赖版本、业务字段无猜测 |
| SFT01 | 相邻迁移链、缺失规则、历史 Schema、中间及最终验证 |
| SFT02 | 保守自动迁移、显式规则边界、子迁移不重复、递归预算 |
| SFT03 | 失败原始 Value 不变、无部分交付、Path Mapping 四状态 |
| MRT01 | Record vector 扩容与 proxy 索引、freeze 后指针稳定、继承 cast path |
| SPT01 | Plan 占位、共享节点、合法递归/非法 representation cycle、构造绑定字段索引 |

R07A–F 主要设计已归档；精确格式协议及 API 原型仍待冻结。上述新增测试编号为归档时分配，不表示已执行。源码基线仍为 v0.8.0 固定提交，未重新审计最新 GitHub。R08 已归档；下一实施任务 M00。



## v0.11 现行阶段状态
R08–10 主体设计已确认归档，EV01–05、AV01–12、JV01–07 全部未运行，见 [caors-execution-async-jobs-design](execution-async-jobs.md)。R11–R13 已完成目标设计，见下文。固定源码基线不变，尚无逐 API 审计或实现验证。


## v0.12 最终实施契约（现行，覆盖历史进度）

D06=A：目标发布 CAORS v0.9.0，完成验收后方可发布，稳定后再进入 v1.0。D07=A：不维护旧 API 兼容层，Gneiss 统一迁移；不承诺与 v0.8.0 源码或 ABI 兼容。设计文档版本独立于软件版本。八模块与 R00–R13 主体设计归档完成；实现、原型、验收均未开始或未确认，不得宣称通过。

### R11 — 迁移与实施
模块级渐进重构，最终统一公共 API；先替代、迁移、再删除。每个公共类型、关键函数、实现文件和测试分类 RETAIN/REFACTOR/REPLACE/MOVE/REMOVE/DEFER/ADD。下表为目标方向，不是源码审计结果。

| 范围 | 初步分类 |
|---|---|
| GUID/Result/Hash | RETAIN/REFACTOR |
| StringName/Type ID/Memory/Allocator/Container/Signal/Callable | REFACTOR |
| 自有数学类型 | REPLACE 为 GLM |
| Meta Context/Layer/Instance | REPLACE 为 Registry/Any Ref |
| Meta Any/Property/Capability | REFACTOR/REPLACE/ADD，按实际审计 |
| Serialization Context | REMOVE |
| Reader/Writer | REPLACE 契约，复用可用实现 |
| JSON/MessagePack | REFACTOR |
| Value/Path/Patch/Diff、Plan/Schema/Migration | ADD |
| Tasks | REFACTOR/REPLACE |
| Execution/Async Runtime/Jobs | ADD/REFACTOR |
| Plugin/Object | M00 审计 Gneiss 依赖后决定 |

| 全局阶段 | 工作 |
|---|---|
| M00 | 固定基线、逐 API/文件/测试审计、记录现有测试结果及历史需求覆盖 |
| M01 | Base/Memory/Container、身份与跨 DLL 原型 |
| M02 | Core/Math、所有权、Callable、Buffer、GLM |
| M03 | Value/Path/Patch/Diff |
| M04 | Meta，沿用 Meta 文档内部 M0–M8 |
| M05 | Serialization Plan/Execution/Format/Schema/Migration |
| M06 | Execution/Queue/Timer/TLS/Drain |
| M07 | Async/Jobs、Completion/DAG |
| M08 | Cleanup/Validation、ABI、平台、性能 |
| M09 | Gneiss 纵向集成 |

Math 可并行；Base/Core 完成后 Execution 可与 Meta/Serialization 并行；Async/Jobs 依赖 Execution 而互不依赖。推荐 redesign/foundation 分支及按需子分支，遵循仓库 AGENTS，未授权不直接修改 main。保留旧 main 可用，非长期兼容层。每批 Codex 任务须列目标文档、决策编号、源码位置、迁移分类、实施范围、验收测试、未决问题。契约冲突先记录并请求确认；不能为编译静默改语义。实际验收写 records，已验证 API 更新 reference/concepts。

### R12 — 验收体系
L0 编译与头文件/模板约束；L1 单元/契约；L2 跨模块；L3 ABI/平台；L4 性能；L5 Gneiss 集成。保留全部历史测试编号及 EV/AV/JV。C++20/CMake，优先复用现有测试设施。

| 平台 | 编译器 | 门槛 |
|---|---|---|
| Windows x64 | MSVC、Clang-cl | 必须 |
| Linux x64 | GCC、Clang | 必须 |
| WebAssembly | Emscripten 单线程 | 必须 |
| macOS ARM64 | Apple Clang | 目标支持，环境待定 |
| Web pthread | Emscripten | 延后 |

适用环境运行 ASan/UBSan/TSan/LSan；记录工具不支持的组合及替代验证，不假称全覆盖。

| P0 原型 | 验证目标 |
|---|---|
| P01 | 跨 TU/DLL Native Identity |
| P02 | 跨 DLL PMR、嵌套分配 |
| P03 | Registry Freeze、地址稳定、Generation |
| P04 | Any/Owned Object、SBO、不可移动、多继承 |
| P05 | Capability 跨 DLL、静态初始化 |
| P06 | Plan 递归、构造绑定、失败候选清理 |
| P07 | Format/Schema 完整逻辑往返 |
| P08 | Executor admission/continuation/drain |
| P09 | Coroutine frame 与 symmetric transfer |
| P10 | Completion/cancel/提前完成竞争 |
| P11 | Jobs DAG 可见性、取消、pump |
| P12 | Web 单线程完整执行流程 |

全部未运行；原型优先于对应模块大规模实施。性能建立可重复基线：身份/名称查询，Core storage/callable/buffer 分配，Meta 属性/调用，Serialization 编译/直接 writer/capture/construct，Value patch/diff/共享，Execution 吞吐/尾延迟/背压，Async frame/恢复/跨线程，Jobs 调度/扩展效率。比较 v0.8.0、直接 C++ 及适用第三方；记录硬件、配置、分配/峰值、WASM 体积、编译时间；阈值待基线，解释明显回退。

v0.12 原稿曾将 Gneiss 最小纵向原型列入发布门槛。现行 [v0.9.0 发布门槛](../../versions/v0.9.0.md#发布门槛)以 CAORS 仓内与平台验收为范围，实际 Gneiss 原型在发布后执行。

### R13 与后续待办
见 [Gneiss Integration](gneiss-integration.md)。M00 是下一实施入口。未决事项：逐 API 审计及 Plugin/Object 归属；身份/PMR/稳定地址；MessagePack 精确编码与历史 Schema 依赖；Continuation 许可、完成竞争、Job memory order/公平性；macOS 环境；性能阈值；Gneiss 领域完整设计。原有未决事项继续有效。新增 P01–P12 为原型索引，不替代已有测试 ID。
