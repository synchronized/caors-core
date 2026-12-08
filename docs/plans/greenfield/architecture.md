---
document_id: caors.greenfield.architecture
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 从零开始设计架构

- 文档版本：v0.07（统一设计快照，候选）
- 日期：2026-12-06
- 目标：现代 C++ 游戏引擎底座
- 基线：CAORS 0.9.0，[源码快照 7868390](https://github.com/synchronized/caors-core/tree/7868390bc5b5c97091075f160f3682fc9feadde9)；前序《CAORS v0.9.0 架构审查与模块依赖治理建议》
- 约束：从零设计，不考虑旧 API、ABI、目录或迁移成本；以下为目标设计，不代表现有实现。

## 1. 定位与设计目标

CAORS 是面向游戏引擎、编辑器、工具和实时应用的原生 C++ 基础设施库，而非完整游戏引擎。提供机制，不规定宿主策略。以 C++20 为候选最低标准，优先考虑 Windows、Linux、单线程 Web；其他平台及线程能力按实际验证声明。

六个核心支柱：内存成本可控、生命周期明确、身份统一、逻辑数据可编辑与迁移、执行可调度、运行时可观测。热路径优先原生数据和连续存储，反射与逻辑值不作为每帧访问的必经路径。实时性能指可测量的低延迟与可控分配，不承诺硬实时。

```mermaid
flowchart TD
 A[Game / Editor / Tools / Server] --> B[Engine Framework]
 B --> C[CAORS Foundation and Runtime]
 C --> D[OS / Hardware / STL]
```

CAORS 不包含 ECS、Scene、Assets、Resource Manager、VFS、Renderer、RHI、Physics、Audio、Input、Window、Gameplay、Plugin Manager、Script VM 或网络框架。宿主拥有对象、资源缓存、帧循环、插件编排与热重载策略；CAORS 提供构建这些系统的基础机制。

## 2. 前序审查与重新设计决策

0.9.0 已经完成 PMR 统一、显式冻结 Registry、不可变逻辑值、Execution/Async/Jobs 分离，以及 Objects/Plugins 等上层管理职责退出。保留这些理念，但不继承现有物理边界。前序审查发现的 Events 对 Memory 的引用、Registration 对 Meta detail 的耦合、Math 注册转发、GLM 全局 PUBLIC 传播以及旧文档描述，均作为重新设计的输入，而不是迁移约束。

| 决策 | 选择 | 理由与代价 |
|---|---|---|
| Base 与 Memory | 最小 Base，完整 Memory | 消除反向依赖；容器与身份必须同步迁出 |
| Containers | 独立逻辑模块 | 统一 allocator 容器与专用容器；主要为头文件，不必独立 DLL |
| Identity | 独立逻辑模块 | 类型身份、GUID、驻留名称统一；内部轻量与运行时接口分开 |
| Core | 保留但严格缩小 | 对象所有权、擦除、可调用对象、字节缓冲；禁止成为杂物箱 |
| Value | 独立并命名 Data | `data::value` 避免 `value::value`，不依赖反射或格式 |
| Events | 吸收同步 Signal | 统一订阅语义，异步执行适配外置 |
| Registration | 合并入 Meta | 同一反射子系统，不再跨模块访问 detail |
| Serialization | Format、Schema、Native 分层 | 离线数据工具不需要 Meta |
| Diagnostics | 独立 | 观测通过注入，不成为底层强制依赖 |
| Math | 独立 GLM 依赖 | 不传播给无数学需求的消费者 |
| Runtime | 单一共享身份域 | 避免跨 DLL 类型编号、驻留表、默认资源分裂 |

## 3. 模块总览（16 个顶级模块）

| 模块 / 命名空间 | 职责 | 明确不负责 |
|---|---|---|
| base | 最小契约、错误、算术、配置 | 动态分配系统、驻留、日志实现 |
| platform | OS、CPU、ABI、虚拟内存、动态库 | 调度策略、CAORS 容器 |
| memory | PMR、堆、分配策略、裸内存、统计 | 对象反射、逻辑值 |
| containers | allocator 容器、专用容器 | 对象管理、内存策略 |
| identity | GUID、类型身份、驻留名称 | 反射注册、内存标签 |
| core | 对象所有权、擦除、调用、缓冲 | 内存策略、事件、逻辑值 |
| data | 不可变逻辑值、路径、差异 | 原生反射、编码格式 |
| math | 数学、几何、变换 | 反射、序列化 |
| diagnostics | 日志、追踪、计数、观测 | 底层分配或调度策略 |
| execution | 执行协议、线程池、定时 | CPU 任务图、协程业务语义 |
| async | 协程、完成、取消、超时 | CPU 任务图 |
| jobs | CPU 并行、依赖图 | 异步 IO 策略 |
| events | 同步订阅、延迟投递 | 线程池、协程运行时 |
| meta | 原生反射、注册、调用 | 逻辑数据与格式编码 |
| serialization | 格式、Schema、原生映射 | 文件 IO、资产管理 |
| integration | 精确的跨模块适配 | 全局服务定位、任意跨层引用 |

## 4. 依赖规则与完整白名单

箭头表示依赖方指向被依赖方。白名单是允许范围而非强制依赖；未列出的直接依赖默认禁止，包括通过聚合头、前置声明、模板特化、链接符号形成的语义依赖。标准库和系统 API 不计入 CAORS 模块边，但仍需管理其平台和 ABI 约束。

| 模块 | 允许直接依赖 |
|---|---|
| base | 无 |
| platform | base |
| memory | base, platform |
| containers | base, memory |
| identity | base, platform, memory, containers |
| core | base, memory, containers, identity（仅 owned_object） |
| math | base, platform |
| data | base, memory, containers, identity, core |
| diagnostics | base, memory, containers, core |
| execution | base, platform, memory, containers, core |
| events | base, memory, containers, core, identity |
| async | base, memory, core, execution |
| jobs | base, memory, containers, core, execution |
| meta | base, memory, containers, identity, core, data |
| serialization | base, memory, containers, identity, core, data, meta |
| integration | base, platform, memory, containers, identity, core, math, data, diagnostics, execution, events, async, jobs, meta, serialization |

拓扑排序验证（依赖先于消费者）：`base → platform → memory → math → containers → identity → core → data → diagnostics → execution → events → meta → async → jobs → serialization → integration`。使用 Python graphlib 对上述候选图进行了无环检查；这不证明实际 C++ 实现无环。Integration 的总集合仅用于顶级图验证，每个适配器必须单独声明精确白名单。

```mermaid
flowchart TD
    platform --> base
    memory --> base
    memory --> platform
    containers --> base
    containers --> memory
    identity --> base
    identity --> platform
    identity --> memory
    identity --> containers
    core --> base
    core --> memory
    core --> containers
    core -->|owned_object| identity
    math --> base
    math --> platform
    data --> base
    data --> memory
    data --> containers
    data --> identity
    data --> core
    diagnostics --> base
    diagnostics --> memory
    diagnostics --> containers
    diagnostics --> core
    execution --> base
    execution --> platform
    execution --> memory
    execution --> containers
    execution --> core
    events --> base
    events --> memory
    events --> containers
    events --> core
    events --> identity
    async --> base
    async --> memory
    async --> core
    async --> execution
    jobs --> base
    jobs --> memory
    jobs --> containers
    jobs --> core
    jobs --> execution
    meta --> base
    meta --> memory
    meta --> containers
    meta --> identity
    meta --> core
    serialization --> base
    serialization --> memory
    serialization --> containers
    serialization --> identity
    serialization --> core
    serialization --> data
    serialization --> meta
```

上图为除 Integration 外的完整允许边集合。Math 的 Platform 边仅用于可选 SIMD 后端。

### 4.1 公共、私有和可选依赖

| 组件 | 公共依赖候选 | 私有/可选依赖候选 |
|---|---|---|
| base | 无 | 无 |
| platform | base | OS API |
| memory | base | platform（虚拟内存策略） |
| containers | memory、base | 无 |
| identity | base | memory、containers、platform；若公共签名使用其类型则升级为公共 |
| core | base、memory、identity（仅 owned_object） | containers；公开容器时升级为公共 |
| math | GLM、按需 base | platform SIMD |
| data | base、identity、core | memory、containers；公开 allocator/容器时升级为公共 |
| diagnostics | base | memory、containers、core；按实际 sink 签名调整 |
| execution | base、core | platform、memory、containers |
| events | base、core | memory、containers、identity |
| async | base、execution | memory、core |
| jobs | base、execution | memory、containers、core |
| meta | base、identity、core、data | memory、containers |
| serialization/format | data、base | memory、containers、core、identity |
| serialization/schema | data、base | memory、containers、identity |
| serialization/native | meta、data、schema | format（直接编码时）、core、memory、identity、containers |

以上是设计候选，不是已验证的 CMake PUBLIC/PRIVATE 结果。公共模板实例化、内联实现和静态库链接传播均需纳入验证。可选功能应拥有独立组件入口，而非通过宏改变公共类型布局。

## 5. Base：最小依赖根

`caors::base` 提供 config、export、assert、error、result、scope_guard、alignment、checked_arithmetic、bit、traits、concepts、source_location。不得依赖其他 CAORS 模块，不拥有默认堆、容器、驻留表或日志管理器。Result 只构造活动分支，不额外分配；调用方提供的 T/E 自身仍可能分配。断言默认可独立终止，可选回调不得要求 Diagnostics 已初始化。

基础无分配哈希与固定状态 SHA-256 归 Base，摘要入口为 `caors/base/sha256.h`。GUID v5 使用的 SHA-1 留在 Identity 内部。哈希不是持久化类型身份，普通进程内哈希不承诺跨版本稳定。标准 chrono 类型直接使用，不重复封装；系统特定时钟由 Platform 提供。

## 6. Platform：系统能力层

`caors::platform` 仅依赖 Base 和系统 API。包含 detection、build_info、system_info、cpu_features、cpu_topology、cache_info、virtual_memory、random、clock、thread、thread_affinity、shared_library。

优先固定结构、span、调用方缓冲区；允许独立标准库拥有类型，但不得使用 CAORS allocator。两阶段容量查询必须明确容量不足、拓扑变化与重试语义。虚拟内存 reserve/commit/decommit/release 区分页粒度与分配粒度；失败返回明确错误，不隐式回退到不同语义。平台能力不支持时显式报告 unsupported。动态库句柄仅管理加载资源，不负责插件生命周期。

## 7. Memory：完整内存子系统

`caors::memory` 统一原始内存协议、策略、所有权与观测。

```text
memory/
  resource/    memory_resource.h, default_resource.h, allocator.h, callback_resource.h
  heap/        heap.h, memory_tag.h, statistics.h
  ownership/   memory_block.h
  arena/       arena_resource.h, linear_resource.h, scoped_arena.h
  pool/        fixed_block_pool.h, size_class_pool.h
  virtual/     virtual_arena.h
  tracking/    tracking_resource.h, debug_tracking.h
  budget/      memory_budget.h
  detail/
```

使用 `std::pmr::memory_resource`，默认资源由共享 Runtime 提供，地址稳定；显式注入资源时调用方负责其寿命。默认 allocator 的复制、移动、赋值、交换及嵌套 uses_allocator 行为必须形成统一契约。释放使用原大小、对齐及等价资源。零字节、非法对齐、溢出、OOM 和异常安全均有测试。

内部依赖：resource 协议不依赖具体策略；heap 使用独立 bootstrap 路径；默认资源建立于 heap；allocator 使用资源协议和默认资源；arena/pool/virtual arena 使用上游资源，virtual arena 可使用 Platform；tracking 装饰上游资源；memory_block 保存资源、地址、大小、对齐；memory_budget 仅管理字节额度和 RAII 凭证。禁止 heap 依赖 tracking/pool，禁止默认资源依赖观测实现。

Memory 不依赖 Containers、Identity、Core 或 Diagnostics。内部索引使用 STL/PMR 容器和独立于全局 new/delete 的私有 bootstrap resource，不得重新进入正在初始化或被跟踪的资源。内存标签使用独立整数 ID 和 string_view 注册，不使用 Identity 的 string_name。

引擎场景：每帧/每 Job 临时内存使用 arena，固定对象使用 pool，大量小对象使用 size class，大型连续存储使用 virtual arena，流式加载使用 budget。Frame reset、worker 生命周期及资源淘汰由宿主决定。

## 8. Containers：容器层

`caors::containers` 依赖 Base、Memory。标准 vector、string、map、set、deque、list 等采用 STL + allocator；不重复实现标准库。专用 small_vector、static_vector、stable_vector、slot_map、ring_buffer 按真实需求实现。容器专用 generational handle 由容器自身定义，不依赖 Core 或 Identity；如需跨容器通用句柄，先论证独立协议，不制造反向依赖。Header-only 不代表无链接依赖，默认分配仍依赖 Memory Runtime。

## 9. Identity：统一身份

`caors::identity` 内部分为 GUID 值类型、编译器名称、运行时类型 ID、声明名称/GUID、驻留名称。GUID 基础值类型不应引入容器或 Runtime；随机生成可使用 Platform。类型编号和驻留表使用 Memory，且共享 Runtime 唯一。

| 身份 | 稳定范围 |
|---|---|
| compiler_type_name<T>() | 工具链相关，诊断与内部原生身份输入 |
| type_id_of<T>() | 同一 Runtime 内，非持久化 |
| declared_type_name<T>() | 声明者维护的逻辑名称 |
| declared_type_guid<T>() | 显式持久身份，跨版本由业务维护 |
| string_name | Runtime 内驻留身份，持久化保存文本 |

类型归一化使用 remove_cvref_t，保留指针和 pointee const；void 返回无效编号。匿名和局部类型不得依赖编译器名称实现跨模块身份。兼容工具链、ODR 一致性、碰撞及失败策略需验证。声明 traits 的特化位于合法的模板特化作用域，统一在公共类型定义旁维护。驻留不应由不可信无限输入触发；查询优先 find，限制或隔离无界增长。

## 10. Core：对象与通用语义

`caors::core` 保留 owned_object、unique_ptr（擦除 deleter）、erased_storage、storage_ops、delegate、unique_function、byte_buffer、shared_byte_buffer。依赖 Base、Memory，按需 Containers。owned_object 使用 Identity 的 type_id 保存实际类型。擦除存储由调用方另行保存身份。`function_ref` 的恢复条件见[本版延期项](../greenfield-architecture.md#候选能力的延期条件)。

原始内存块归 Memory，对象构造析构归 Core；字节缓冲归 Core，因为它表达拥有式字节数据、增长、冻结和切片语义。冻结后旧可写视图失效；共享切片持有原分配。外部 PMR 借用寿命必须明确，发布长期数据时可复制到长期资源。擦除操作表、回调与析构代码必须在使用期间保持模块加载。通用 callable 与事件订阅分开。

## 11. Data：逻辑数据模型

`caors::data::value` 独立于 Meta、Serialization、Events、Execution。支持 null、bool、i64/u64/f32/f64（允许 NaN 与无穷）、GUID、字符串、二进制、Record、Sequence、Map、Tagged Value；不可变共享值与显式 builder。Path 支持字段、索引、元素身份、映射键、显式 tagged_payload；Patch/Diff 具备确定性、失败原子性和路径诊断。identified_sequence 的元素 GUID 唯一且非 nil。明确浮点 NaN、负零、数值转换、哈希一致性与资源寿命。

用于 Inspector、Undo/Redo、Prefab 差异、存档、Schema 迁移、Editor IPC、热重载状态。逆向 Patch 需要保存旧值或显式计算，不默认所有 Patch 可逆。网络同步仍需宿主定义协议与冲突策略。禁止用 DOM 替代高频 ECS 原生存储。

## 12. Math

`caors::math` 提供 vector、matrix、quaternion、transform、projection、geometry；GLM 只由 Math 传播。纯计算仅依赖 Base/GLM，运行时 SIMD 后端可依赖 Platform。统一坐标系、深度范围、矩阵索引、四元数顺序、精度与退化几何契约；候选沿用 0.9.0 右手系、零到一深度、m[col][row]、四元数 wxyz。反射注册与编码适配在 Integration，不由 math.h 聚合入口引入。

## 13. Events、Execution、Async、Jobs

- Events：signal、connection、scoped_connection、sink、dispatcher、event_queue；同步分发与主动推进队列。明确回调重入、订阅修改、断开、异常和线程安全。默认不依赖 Execution/Async。
- Execution：executor_ref、manual_executor、serial_executor、thread_pool、timer_service；定义投递成功/失败、关闭、已预留续体兑现、线程亲和性与背压。
- Async：task、runtime、scope、completion_source、取消、超时、when_all/when_any；结构化并发、唯一终态、外部完成竞争、协程帧资源寿命。Web 单线程支持宿主推进。
- Jobs：scheduler、graph、graph_builder、job_handle、job_context、parallel_for/reduce；CPU DAG 校验、批量提交、任务粒度、worker 临时内存、依赖计数。Work stealing 按基准验证，不默认引入复杂调度。不得在同一受限执行器上阻塞等待自身工作。

```mermaid
flowchart TD
 I[integration/async_jobs] --> A[async]
 I --> J[jobs]
 A --> E[execution]
 J --> E
 E --> C[core]
 V[events] --> C
 C --> M[memory]
```

## 14. Meta 与 Registration

`caors::meta` 包含 native、descriptor、registry、registration、value、cap、invocation、detail。Native type ops 描述大小、对齐、构造、析构、移动；Descriptor 描述名称、GUID、属性、方法、继承、注解；Registry 显式 builder 验证并冻结；Access/Invocation 提供 any、any_ref、const_any_ref、property、method、capability。注册 DSL 属于 `meta::registration`，不再独立顶级模块。

Meta 从 Data 复用路径段、身份序列和数值转换规则。Data 保持独立，Meta 禁止依赖 Serialization。Capability 使用 capability<T>() 与 Runtime type_id，无通用 GUID/版本登记要求。Codec 等扩展通过通用 capability 机制由上层定义，Meta 不引用具体 codec 类型。Registry 由宿主拥有，冻结后只读查询；借用视图、擦除对象、注册代与提供代码的动态库必须具有明确寿命。热重载由宿主构建候选代、验证、迁移、发布、排空旧调用、销毁旧对象与注册代，最后卸载旧模块。禁止隐式静态注册作为唯一入口。

## 15. Serialization

```mermaid
flowchart TD
 N[serialization/native] --> M[meta]
 N --> S[serialization/schema]
 N --> D[data]
 M --> D
 S --> D
 F[serialization/format] --> D
```

Format：JSON、MessagePack、候选 Binary；Schema：离线验证、版本与迁移；Native：Plan、Codec、字段映射与原生对象恢复。格式与 Schema 不依赖 Meta，也不要求加载 Gameplay 模块。直接原生编码可避免构造完整 DOM，但必须与逻辑值路径语义一致。明确 UTF-8、数值精度、重复键、尾部字节、递归深度、输入大小、失败原子性、未知字段及迁移策略。文件和网络 IO 由宿主负责。

## 16. Diagnostics 与 Integration

Diagnostics 提供 logger、log_sink、log_level、trace_event、trace_sink、counter、profiler、scoped_zone。Base 断言独立；Memory、Execution、Jobs 等模块定义自己的轻量 observer 协议，Diagnostics 不被底层强制引用。观测无订阅时尽可能低开销；预分配缓冲、独立资源、重入保护、明确丢弃计数、不在内部锁下调用外部回调，回调不抛异常。Crash 路径与普通日志路径分开，不假设分配和锁安全。

| Integration 适配器 | 精确直接依赖候选 |
|---|---|
| math_identity | math、identity |
| math_meta | math、meta、identity（若声明身份） |
| math_serialization | math_identity、meta、serialization/native |
| async_jobs | async、jobs |
| events_execution | events、execution |
| events_async | events、async |
| execution_diagnostics | execution、diagnostics |
| memory_diagnostics | memory、diagnostics |
| memory_containers | memory、containers |

每个适配器独立头文件和构建入口，不依赖全量 Integration。涉及模板 traits 的数学身份特化必须在所有相关实例化之前一致可见，避免跨 TU/动态库 ODR 差异。

## 17. 循环依赖风险与处理

| 风险 | 解决方案 |
|---|---|
| Base ↔ Memory | Base 不拥有 allocator、容器、驻留系统 |
| Memory ↔ Platform | Platform 不使用 CAORS allocator/容器 |
| Memory ↔ Containers | 内部 STL 与独立 bootstrap resource |
| Memory ↔ Identity | 独立 memory_tag，不调用 string_name |
| Memory ↔ Core | 原始内存所有权归 Memory，对象归 Core |
| Containers ↔ Core | slot_map 自有句柄，不引用 Core |
| Identity ↔ Meta | 身份协议独立于反射 |
| Core ↔ Events | Core 仅 callable，Events 管订阅 |
| Data ↔ Meta/Serialization | 原生映射由 Serialization/native 负责 |
| Math ↔ Meta | Integration 适配 |
| Execution ↔ Jobs/Async | Execution 只定义执行机制，组合外置 |
| Memory/Execution ↔ Diagnostics | 低层定义 observer，高层适配 |
| Meta ↔ Registration | 同一子系统内部组织 |
| Meta ↔ Serialization | 通用 capability，不引用具体 Codec |

还要检查运行时循环：allocate→observer→log→allocate；默认资源初始化→标签表→默认资源；关闭执行器→等待自身任务；注册代持有回调→模块无法卸载。源码 DAG 无环不等于调用链、初始化或所有权图无环。回调采用明确注册/注销、弱引用或显式所有权，避免共享指针环。

## 18. 命名空间规范

顶级公共目录、模块和规范命名空间对应；普通功能子目录不必对应。命名空间表达语义，不表达物理路径。根 `caors` 不批量导出模块类型，不保留旧别名。每个公共类型只有一个规范归属；宏统一 CAORS_ 前缀。命名空间不是访问控制或依赖约束。

```text
caors
  base
  platform
  memory
  containers
  identity
  core
  data
  math
  diagnostics
  execution
  async
  jobs
  events
  meta
    registration
    cap
  serialization
    json
    messagepack
    binary
    schema
    native
  integration
    math_identity
    math_meta
    math_serialization
    async_jobs
    events_execution
    events_async
    execution_diagnostics
    memory_diagnostics
    memory_containers
```

| 物理路径 | 规范 API |
|---|---|
| memory/arena_resource.h | caors::memory::arena_resource |
| memory/fixed_block_pool.h | caors::memory::fixed_block_pool |
| core/unique_function.h | caors::core::unique_function |
| math/geometry/aabb.h | caors::math::aabb |
| data/value.h | caors::data::value |
| meta/registration/type_builder.h | caors::meta::registration::type_builder |
| meta/cap/sequence.h | caors::meta::cap::sequence |
| serialization/json/encode.h | caors::serialization::json::encode |
| serialization/native/plan.h | caors::serialization::native::plan_set |
| integration/await_job.h | caors::integration::async_jobs::await_job |

公共 API 通常两级命名空间（caors::memory），独立语义子系统允许三级（caors::serialization::json），避免按目录机械增加层级。各模块拥有自己的 detail；公共模板所需 detail 可安装但不属于稳定 API；完全私有头放 src，不安装。禁止跨模块 detail 访问；需要共享时设计正式协议。禁止公共头 using namespace，ADL 扩展与 traits 特化必须有明确归属。命名采用 snake_case，私有成员尾部下划线，traits 后缀 `_traits`，宏大写 CAORS_，CMake 内部目标 caors_，公开目标 caors::。不引入全局 inline version namespace；工程版本、Native ABI、Schema、插件协议与持久 GUID 分别管理。

## 19. 0.9.0 能力归属对照

| 旧归属 | 新归属 |
|---|---|
| base::heap、allocator、memory_resource、memory_tag | memory |
| base::string、vector、map、small_vector 等 | containers |
| base::guid、type_id、compiler_type_name、string_name | identity |
| core::type_name_traits、type_guid_traits | identity |
| base::sha256 | base/hash（候选） |
| base::clock | 标准 chrono；平台特殊时钟归 platform |
| core::arena_resource、memory_block | memory |
| core::resource_budget | memory::memory_budget（字节预算） |
| memory::unique_ptr | core::unique_ptr |
| core::owned_object、erased_storage、storage_ops | core |
| core::delegate、unique_function、byte_buffer | core |
| core::signal、connection、sink | events |
| core::value、identified_sequence、path、patch、diff | data |
| registration::type_builder 等 | meta::registration |
| math/registration.h | integration/math_meta |
| serialization::plan_set | serialization::native::plan_set |
| integration::await_job | integration::async_jobs::await_job |

不保留旧路径或根别名。上述是语义归属方案，不是机械改名清单。

## 20. 目录与构建组织

公共头默认直接放在 `include/caors/<module>/`。Base、Core、Identity 按文件名查找接口，例如 `base/sha256.h`、`core/owned_object.h` 和 `identity/guid.h`。当调用方通常按一个功能族查找多个头时再分目录，例如 Math 的几何类型、Meta 的反射能力、Serialization 的 JSON 和 MessagePack。Integration 的单头适配器也可直接放在模块目录。

组件依赖仍按职责审计。Core 的 ownership、functional、buffer 和 Identity 的 guid、declared、runtime 用于描述依赖方向。私有实现可按这些职责组织在 `src/`；公共模板共用的内部头可放在模块的 `detail/`。

```text
caors/
  include/caors/
    base/ platform/ memory/ containers/ identity/ core/
    data/ math/ diagnostics/ execution/ async/ jobs/ events/
    meta/registration/ meta/cap/
    serialization/json/ serialization/messagepack/ serialization/binary/
    serialization/schema/ serialization/native/
    integration/
  src/caors/<module>/detail/
  tests/<module>/
  benchmarks/<module>/
  examples/
  tools/check_dependencies.py
  cmake/
  docs/architecture/ contracts/ reference/ decisions/
```

区分 namespace、directory、source module、CMake target、binary 五种边界。每个模块建立内部 INTERFACE/OBJECT 或编译目标；公共组件只在确实支持独立消费时导出。保留 `caors::caors` 聚合入口。共享状态集中在唯一 Runtime；不能将同一 OBJECT/STATIC 实现重复链接进宿主与插件。Math 单独传播 GLM；若 Math 编译实现仍在统一 Runtime 中，独立消费需要额外设计目标与链接布局，不能仅靠别名实现。公共模板、生成配置、符号可见性、PIC、安装包、静态链接传递依赖均需验证。

## 21. Runtime、ABI 与生命周期

Runtime 寿命：默认资源、内存标签、类型 ID、驻留表、基于 type_id 的 capability 身份。宿主/子系统寿命：Registry、Executor、Pool、Dispatcher、观测器。操作寿命：Job、Async Scope、Arena Scope、临时值。避免巨大 context/service locator。宿主显式创建、关闭与销毁子系统。

共享 C++ 对象的 EXE/DLL 必须使用同一 Runtime、兼容编译器、CRT/STL、异常/RTTI、公共配置与类型定义。私有静态 Runtime 只能在隔离边界内使用；独立 Runtime 之间交换显式字节协议，不传 PMR 指针、DOM、any、注册视图或 ops。公共跨工具链插件协议使用版本化 C ABI、固定布局、struct_size、GUID 字节和明确分配/释放方。关闭顺序：停止接纳工作、取消/排空、注销回调、释放借用与对象、销毁注册代及资源、卸载代码。具体依赖顺序由宿主拥有关系决定。

## 22. 工程治理与验收

1. CI 扫描公共/私有头、CPP、聚合入口，生成 include 图、模块图、SCC；拒绝未授权边和跨模块 detail。
2. 对 CMake target 链接图、PUBLIC/PRIVATE/INTERFACE 传播、生成头、安装消费进行独立检查；公共头逐个自包含编译。
3. 验证默认资源初始化、并发首次驻留、OOM、对齐、溢出、递归观测、资源销毁、跨 DLL 分配释放与类型身份。
4. 验证 Registry 冻结、借用、模块卸载、取消/完成竞争、执行器关闭、任务图循环和 Web 主动推进。
5. Data/Serialization golden fixtures、数值边界、Patch 原子性、Schema 离线迁移、输入资源限制。
6. 性能基准：分配吞吐与尾延迟、任务提交/完成成本、并行扩展性、反射调用、Value diff、编码成本、无观测器开销；阈值由真实宿主和基准确定，不虚构数值。
7. 真实宿主原型：帧任务图、原生组件、Inspector、Undo/Redo、存档、Gameplay 动态库生命周期。至少验证静态/共享及必要平台，适用 ASan/UBSan/TSan 等工具。

## 23. 架构决策收口（v0.02）

本节优先于前文的候选表述。本文仅定义架构，不安排实施批次、工期或代码任务。配套《contracts.md》定义跨模块行为约束；模块详细设计不得自行放宽这些约束。

| ID | 决策 | 理由 / 拒绝方案 |
|---|---|---|
| A01 | 保留 16 个逻辑模块 | 职责明确；不将逻辑模块数量等同于二进制数量 |
| A02 | Base 不依赖 Memory；不提供拥有式动态容器 | 避免基础层循环；不另设 Foundation |
| A03 | Memory 拥有 PMR、默认堆、裸块、Arena、字节预算 | 内存策略与原始存储统一；Core 只负责对象语义 |
| A04 | Containers 独立，普通 STL 别名仅在统一分配契约有价值时提供 | 不重写 STL；Memory 内部不得引用 Containers |
| A05 | Identity 独立；GUID 值和声明 traits 为轻量入口，驻留为运行时入口 | 避免纯身份值强制链接驻留服务；不新增顶级 Hash 模块 |
| A06 | Core 保留 ownership、functional、buffer 三个内部边界 | 不将对象擦除、字节数据和分配策略混淆 |
| A07 | Data 为规范名称 | 不保留 Value 顶级命名空间；逻辑值不依赖 Meta |
| A08 | Registration 属于 Meta；格式与 Schema 不依赖 Meta | 允许 Meta 内部共享模型，禁止反射向具体 Codec 反向依赖 |
| A09 | 底层观测协议由被观测模块拥有 | 不引入 Diagnostics 反向依赖或全局日志服务定位 |
| A10 | 单一共享身份域；宿主显式拥有子系统 | 不使用巨大全局 context；不允许静态副本跨 DLL 交换 C++ 对象 |
| A11 | C++20、异常与 RTTI 开启为初始候选配置 | 不承诺无异常或无 RTTI 构建；不把平台支持等同于编译通过 |
| A12 | GLM 仅由 Math 公共传播 | 数学注册与序列化外置；不强制非数学消费者引入 GLM |

### 23.1 轻量接口与内部组件

模块白名单是上限；实际组件还需满足以下更严格的边界。箭头指向依赖项。

| 组件 | 允许的内部或外部直接依赖 |
|---|---|
| memory/protocol | base、STL；标准 PMR 别名与资源借用协议 |
| memory/heap | memory/protocol、base；必要时 platform |
| memory/allocator | memory/protocol、memory/heap、base |
| memory/ownership | memory/protocol、memory/heap、base |
| memory/strategies | memory/protocol、memory/heap、memory/ownership、base；虚拟策略可用 platform |
| memory/tracking | memory/protocol、memory/heap、base；内部独立资源，不跟踪自身元数据 |
| memory/budget | base、memory/protocol、memory/heap；不依赖 Core |
| identity/guid | base；随机生成实现可用 platform |
| identity/declared | identity/guid、base；不依赖驻留服务 |
| identity/runtime | identity/declared、base、memory、containers |
| core/ownership | base、memory；仅 owned_object 使用 identity/runtime 的 type_id |
| core/functional | base、memory；可使用 core/ownership |
| core/buffer | base、memory、containers |
| serialization/format | base、data、memory、containers、core、identity；禁止 meta |
| serialization/schema | base、data、memory、containers、identity；禁止 meta |
| serialization/native | base、meta、data、memory、containers、core、identity、serialization/schema；直接编码可用 format |

表中的组件名用于依赖审计，公共头布局见[目录与构建组织](#20-目录与构建组织)。多个组件可以共用一个 CMake target。组件内部也禁止反向依赖。若默认堆需要 OS 熵或页操作，使用 Platform 的无 CAORS 分配接口；不得通过 Identity 获取标签。

### 23.2 尚未充分定义的归属

- Base 提供无动态分配的通用 hash mixing、字节哈希及固定状态 SHA-256；GUID v5 的 SHA-1 实现可私有保留于 Identity，不能将 SHA-1 用于安全认证。持久摘要与进程内哈希严格区分。
- Clock：直接使用 `std::chrono` 表达标准时间；Platform 仅封装系统特有计时能力。Execution 不自建全局时钟服务。
- Handle：slot_map、Jobs 等各自定义强类型句柄；不为共享 index/generation 布局引入 Core 或 Identity 依赖。句柄不是持久 GUID。
- `memory::memory_block` 只拥有裸字节；`core::byte_buffer` 提供逻辑长度、容量和共享冻结语义；`core::owned_object` 管理对象析构。三者不互相替代。
- `core::unique_ptr` 不作为本版新增公共类型；普通所有权使用 STL，运行期擦除所有权使用 owned_object。
- `meta::cap` 是规范命名空间与目录；`serialization::schema`、`native`、各格式为语义子空间；普通物理分类目录不新增公共命名空间。

### 23.3 构建边界的可执行含义

内部编译目标负责模块隔离；最终共享 Runtime 聚合有状态实现一次。公共组件 facade 可仅提供本组件头文件使用需求并链接同一个 Runtime，但这不等于二进制裁剪。若要真正只链接部分实现，必须另行证明依赖闭包、共享身份和符号导出正确。Math 的独立目标不得通过统一 Runtime 的 PUBLIC 链接接口传播 GLM。聚合入口可显式依赖 Math。安装包按所选组件查找依赖，不能无条件要求 GLM。

### 23.4 待验证而非待实施的事项

| 问题 | 所需设计证据 |
|---|---|
| 默认资源和标签初始化 | 无递归、无跨模块静态初始化依赖的原型 |
| 类型身份 | 同名不同类型、局部类型、跨 DLL、ODR 的行为证据 |
| 容器分配传播 | 嵌套容器、跨资源移动和失败安全测试 |
| Core 擦除存储 | SBO、过对齐、抛异常移动、代码模块寿命 |
| Math 独立消费 | 无 GLM 的 Base/Memory 消费与安装包验证 |
| 执行与关闭 | 取消/完成竞争、拒绝投递、单线程主动推进 |
| Data/Meta/Serialization | 不加载 Meta 的纯格式消费、冻结代与 Plan 寿命 |

这些是设计验收条件，不是已批准的实施计划。未获得原型证据前不承诺性能数字或 ABI 稳定性。

## 24. 参考与限制

- [CAORS 0.9.0 CHANGELOG](https://github.com/synchronized/caors-core/blob/7868390bc5b5c97091075f160f3682fc9feadde9/CHANGELOG.md)
- [现有构建文件](https://github.com/synchronized/caors-core/blob/7868390bc5b5c97091075f160f3682fc9feadde9/src/CMakeLists.txt)
- [现有跨模块边界](https://github.com/synchronized/caors-core/blob/7868390bc5b5c97091075f160f3682fc9feadde9/docs/concepts/module-boundary.md)
- 前序文档：CAORS-v0.9.0-architecture-review.md。

本稿在 v0.01 全文基础上复审，并增加第 23 节决策收口；保留前序架构审查、循环依赖与命名空间讨论。新增的 Base 哈希归属、组件公共/私有依赖候选及细化验收契约属于设计决策。候选顶级依赖图已通过拓扑排序检查，但未实现、编译、测试或测量目标架构，也未完成旧源码全量依赖扫描。本文是总体架构基线，不是最终 API 规格或已批准实施计划。

## v0.05 详细设计关联

Memory 与 Containers 的内部组件及行为见 [详细设计](memory-containers.md)。本版不改变顶级依赖白名单。


本版审查修订：Memory §2 细粒度内部白名单为内部权威，架构 §23.1 为粗粒度外部上限。math_meta、math_serialization 可按需单向依赖 math_identity；其余适配器互依赖默认禁止。Core 不新增 unique_ptr；旧归属对照中的该名称仅表示原能力归属，不代表保留 API。详见 [总体一致性审查](consistency-review.md)。
