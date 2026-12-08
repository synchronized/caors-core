<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# v0.10 模块边界核对

2026-12-08 以功能分支提交 `a171347e` 为基线，对照[16 个逻辑模块及允许依赖](../plans/greenfield/architecture.md#4-依赖规则与完整白名单)、[适配器设计](../plans/greenfield/integration.md)、已跟踪的头文件与实现、[构建目标](../../src/CMakeLists.txt)和[安装包组件清单](../../cmake/caorsConfig.cmake.in)。下表记录可以直接定位的接口及差异。行为证据来自对应的专项记录，最终候选的跨平台、性能及发布验收仍待执行。

## 模块与消费入口

组件列省略 `caors::`。各组件可把调用方链接到同一 Runtime；物理库裁剪与逐模块独立编译需要单独验证。

| 模块 | 安装组件 | 核对的功能、专项证据或差异 |
| --- | --- | --- |
| Base | `base` | `base/result.h`、`assert.h`、`sha256.h` 已落地。设计示例中的通用 checked arithmetic 与 scope guard 缺少对应公开入口。[基础原语验证](2026-12-07-foundation-integration.md#八个组件与-base-源码边界) |
| Platform | `platform` | 可用处理器数、CPU 指令支持、虚拟内存与动态库已有接口。CPU/缓存拓扑枚举与线程亲和性设置仍是候选，可用处理器数量只提供一个计数。[实际支持范围](../reference/platform.md) |
| Memory | `memory` | 默认堆、PMR、固定块池、场景 Arena 和字节预算均有入口，宿主全局分配函数可独立接入。[堆消费记录](2026-12-07-foundation-integration.md#正式堆接入宿主的全局分配函数) |
| Containers | `containers` | 常用容器、`small_vector` 和 `slot_map` 位于模块内，编号冲突与槽位退休已有验证。[句柄原型](2026-12-06-greenfield-p13.md) |
| Identity | `identity` | GUID、驻留名、类型名/GUID 声明和运行期编号分开；跨模块共享类型与私有类型已有专项。[插件类型身份](2026-12-07-foundation-integration.md#插件私有类型身份) |
| Core | `core` | `owned_object`、擦除存储、delegate、unique_function 和共享缓冲有入口。详细设计单列的 `function_ref` 未提供同名公开类型。[所有权与缓冲](2026-12-07-greenfield-p14.md) |
| Data | `data` | 值、身份序列、Path、Patch、Diff 已归位。构建器接受暂存资源，值可活过暂存资源；详细设计的“显式深复制到另一资源”没有对应的公开 value 接口。[Data 参考](../reference/data.md) |
| Math | `math` | GLM 配置、退化输入检查、矩阵求逆与投影有入口。当前按标量实现验收，SIMD 的对照需有实际后端。[Math 当前边界](../reference/math.md#当前边界) |
| Diagnostics | `diagnostics` | 同步日志、有界缓冲、区间与饱和计数可独立使用；内存、执行器观测各有适配器。[观测验证](2026-12-07-foundation-integration.md#诊断计数与手动队列追踪开销) |
| Events | `events` | signal、连接和 dispatcher 均在模块内；队列固定批次、满载拒绝、关闭行为已有专项。[队列验证](2026-12-07-foundation-integration.md#events-全量派发与关闭) |
| Execution | `execution` | 手动、串行、线程池与定时服务有入口。关闭、拒绝与已预约续体排空已有专项。[执行器验证](2026-12-07-foundation-integration.md#execution-关闭与续体排空) |
| Async | `async` | task、scope、完成源、定时等待均有入口。协程帧对齐和场景卸载已有专项。[协程帧验证](2026-12-07-foundation-integration.md#windows-下返回扩展对齐值的协程) |
| Jobs | `jobs` | 作业图、调度器、分块归约有独立入口；协程等待经 `async_jobs` 接入。[安装消费](2026-12-07-foundation-integration.md#独立请求作业调度与协程等待) |
| Meta | 聚合目标 `caors`，包未导出 `meta` | 类型解析、显式注册及冻结代均已落地。注册接口已归入 Meta；单独选择组件和实际 Data 依赖仍需决定。[注册消费](2026-12-07-foundation-integration.md#meta-注册接口与安装消费) |
| Serialization | `serialization_format`、`serialization_schema`、`serialization_native` | 前两项已有省去 Meta 头文件的安装消费证据，原生存档可单独消费。数学存档仍有面向数学类型的聚合入口。Schema 的初值和范围职责已同步[配置约定](../reference/serialization.md#配置的业务约束)。[离线存档验证](2026-12-07-foundation-integration.md#离线存档格式与-schema) |
| Integration | 九个具名适配器 | `math_identity`、`math_meta`、`math_serialization`、`async_jobs`、`events_execution`、`events_async`、`execution_diagnostics`、`memory_diagnostics`、`memory_containers` 均能按名请求。数学存档头位于 Serialization，其余八项的消费入口在 Integration。[各项消费证据](../plans/greenfield/integration.md) |

## 集中讨论事项

以下是首轮核对时提请确认的事项，落实结果见[决定落实与消费验证](#决定落实与消费验证)。

1. **纯反射怎么接入。** 游戏可以使用注册 API，但 `find_package(caors REQUIRED COMPONENTS meta)` 目前无法配置。Meta 有四处直接引用 Data：两个 `identified_sequence` traits、公开值路径复用的三个路径段，以及标量转换实现使用的 `data::numeric_cast`。最后一处位于编译实现中，单移 traits 不能消除这条边。建议保留单向 Meta → Data，更新允许依赖并给纯反射消费者提供 `caors::meta`。反方向继续禁止。在新安装前缀只请求 Meta，注册带身份序列的类型并执行路径和数值转换，可作为验收。若坚持 Meta 完全独立于 Data，则先确定共享的路径段、数值规则及 traits 的归属，再导出组件。
2. **数学存档的公共入口。** `serialization/math_records.h` 包含 `integration/detail/math_types.h`，`serialization.h` 主动包含 `math.h`。这解释了两条与模块白名单不一致的边。已验证的 `serialization/native.h` 和离线格式入口可独立使用。建议将数学登记入口归到 Integration，通过既有 `math_serialization` 组件显式使用；采用此方案时需一起迁移包含聚合头或调用 `serialization::register_math_records` 的工程。[现有数学登记约定](../reference/math.md#冻结计划的具名记录)
3. **哪些候选能力进入本版。** 建议按已有游戏调用方收口。Base 的通用算术/清理工具和 Core 的通用借用调用包装，等出现现有接口难以表达的调用点再引入。Platform 拓扑及线程绑定待有消费者和多处理器组验证环境；Data 跨资源深复制待有明确的持久资源所有权需求。存档升级已有调用方明确给定的相邻版本迁移链；可配置的特殊浮点接受规则、未知字段原样保留、自动选路的迁移图在设计中的范围仍需区分。建议本版保留现有存档行为，有下游格式或兼容样本再扩展。这些是范围建议，纳入或延期均需更新相应验收条目。[Platform 原规划](../plans/foundation/platform-design.md) · [迁移接口](../../include/caors/serialization/record_migration.h)

## 本次核验与限制

- 在 Windows x64 上，用已有 `a171347e` 的共享安装包对每个组件分别调用 `find_package(caors CONFIG … COMPONENTS <name>)` 并检查导入目标。13 个具名基础或运行模块、3 个序列化组件和 9 个适配器均成功，单独请求 Meta 确认未提供。重跑该安装包的 `caors.installed_consumer` 通过。这 25 项配置检查仅覆盖目标可发现性；逐项运行证据见上表。
- 复用[仓库 include 检查器](../../tests/architecture/check_includes.py)，保留六个基础模块的严格规则和文件例外，临时按架构第 4 节加入其余十个模块并允许 Math 使用 GLM。检查包含模块头、实现和顶级聚合头，展开 `caors/config.h`。将 Async、Meta、Serialization 中五处只用异常开关或默认对齐值的包含改为 `base/config.h` 后，剩余六处字面量引用均列于前两项讨论。仓库常规检查仍覆盖六个基础模块。该扫描无法证明模板实例化、前置声明及链接符号的全部依赖。
- 修改配置头引用后，在本机 Windows clang-cl 共享 Release 重建并运行 `caors.headers`、`caors.async.runtime`、`caors.meta.registry`、`caors.registration.batch`、`caors.serialization.core`、`caors.serialization.value`，6 项通过。包含独立 Schema 快照与迁移验证，以及构造保留初值、缺失可选字段保留原值的恢复用例。[Schema 测试](../../tests/serialization/value/data_schema_test.cpp) · [恢复测试](../../tests/serialization/value/plan_restore_test.cpp)
- 同一候选提交的 Windows、Linux、单线程 Web 整体验收，Linux ASan、Windows clang-cl 协程帧与 v0.9.0 同机性能对照仍在[版本计划](../plans/greenfield-architecture.md#版本收口前的剩余工作)中。

## 决定落实与消费验证

在 `ab72e5e7` 后的同一批功能分支改动上复验。Meta 可独立请求，原生序列化与数学反射组件通过 CMake 显式依赖 Meta。依赖检查器现覆盖九个模块，包括 Data、Meta 和 Serialization。新增反例检查 Data 引用 Meta、通用序列化头引入 Math 或 Integration 时的诊断。[依赖检查](../../tests/architecture/check_includes.py)

| 环境与入口 | 结果 |
| --- | --- |
| Windows x64 clang-cl 19.1.7 共享 Release、单线程 Emscripten 静态 Release，分别安装到新目录 | 两端分别从独立 CMake 工程只请求 `meta` 或 `math_serialization`，四次编译和运行均通过。纯反射工程禁用 GLM 查找，并检查聚合目标与数学目标均未导入。游戏注册背包的身份序列，按 GUID 定位物品数量，接受整数值、拒绝带小数的输入并读回数量。[背包用例](../../tests/installed_package/components/meta.cpp) |
| 上述两份安装包中的数学存档适配器 | 游戏通过 `integration::register_math_records` 登记一次，将变换分别写成 JSON 和 MessagePack，恢复平移、旋转与缩放后可继续反射编辑。两个新前缀均不含旧的数学存档注册头。[数学存档用例](../../tests/installed_package/math_serialization_component/save_game.cpp) |
| Windows 共享 Release 仓内回归 | 12 项 CTest 通过，包含两项架构检查、公共头、普通与数学存档、四个组件消费者、场景宿主、存档插件生命周期和 Async 运行时（含扩展对齐协程帧）。 |
| 单线程 Web 静态 Release 仓内回归 | Node 下运行 `caors.integration.scene_host` 通过，覆盖静态模块的场景读档、任务及关闭流程。 |

候选能力的范围、理由和恢复条件统一维护在[本版延期项](../plans/greenfield-architecture.md#候选能力的延期条件)。本次为功能分支专项验证，最终候选的跨平台整体验收、Linux ASan 和同机性能对照继续由[版本计划](../plans/greenfield-architecture.md#版本收口前的剩余工作)跟踪。
