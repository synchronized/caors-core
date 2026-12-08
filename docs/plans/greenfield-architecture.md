<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 完整架构调整开发计划

[v0.10.0 版本目标](../versions/v0.10.0.md)覆盖完整架构。以下阶段属于同一次版本交付。设计依据见 [greenfield v0.07 设计索引](greenfield/README.md)，P 编号对应本版的[技术原型验证计划](greenfield/prototype-validation-plan.md)。

## 基础模块迁移前的阶段评审

六项原型的证据支持进入阶段 3。以下行为作为本版迁移的约束。实现分支逐批接入真实模块、仓内调用方和安装测试，再验收对应生产接口。

| 原型与证据 | 迁移采用的行为 | 后续验收边界 |
| --- | --- | --- |
| [P00 组件消费](../records/2026-12-06-greenfield-p00.md) | 普通组件的消费者可独立配置，Math 与聚合入口按需引入 GLM。宿主和共享插件共用一个 CAORS Runtime，静态构建支持单宿主。 | 八个正式入口和 Base 独立编译范围见[组件复验](../records/2026-12-07-foundation-integration.md#八个组件与-base-源码边界)。全部 16 个模块及九个具名适配器的公共头、私有头和实现已接入[本地依赖检查](../guides/development.md#基础模块的-include-依赖)。游戏类型声明可单独包含 [Identity 轻量入口](../reference/traits.md#头文件边界)，完整名称头继续提供容器内建名称。后续组件按实际消费需求决定。 |
| [P01 内存自举](../records/2026-12-06-greenfield-p01.md) | 元数据使用独立后端，宿主选择是否委托全局分配；插件可使用私有资源和原位构造。 | Memory 迁移时按实际后端复验自举、分配失败、跨线程释放和跟踪回调。 |
| [P02 容器传播](../records/2026-12-06-greenfield-p02.md) | 按[同体系传播契约](greenfield/memory-containers.md#10-allocator-与容器传播c-alloc)构造嵌套元素。混用 CAORS 与标准 PMR 容器时由调用方显式传入所需资源。 | 复验指定目的资源的复制、移动、扩容失败及源堆销毁后的使用。 |
| [P03 类型身份](../records/2026-12-06-greenfield-p03.md) | 模块局部类型按加载域隔离，共享类型在首次查询前登记。具体类型借用与跨模块能力按[Meta 约定](greenfield/meta-serialization.md#meta)访问。 | Identity 已按二进制映像的加载寿命分配私有编号，Meta 注册表使用 CAORS 编号。平台专项结果见[正式模块接入记录](../records/2026-12-07-foundation-integration.md#插件私有类型身份)。运行时编号只在本次运行中有效。 |
| [P04 插件卸载](../records/2026-12-06-greenfield-p04.md) | 宿主建立静止期，排空在途工作、解除借用并销毁依赖插件代码的对象后卸载。 | Windows 共享 Runtime 已复验[在途读档、对象与注册代析构、动态库卸载](../records/2026-12-07-foundation-integration.md#插件卸载时排空在途读档)。Linux 动态库随平台集成复验。 |
| [P05 续体预约](../records/2026-12-06-greenfield-p05.md) | 续体默认按需增长，可显式固定容量。预约可在关闭后兑现；场景任务协作取消并在原执行器排空。 | 三种正式执行器已接入续体容量策略，[关闭与排空复验](../records/2026-12-07-foundation-integration.md#execution-关闭与续体排空)覆盖分配失败及已预约回调。Async 已复验[场景卸载与共享等待](../records/2026-12-07-foundation-integration.md#async-场景卸载与共享等待)。默认与显式资源、构造失败和取消后的释放已完成[帧分配复验](../records/2026-12-07-foundation-integration.md#async-协程帧的内存资源)。单线程队列基准的结论限于其测量负载。 |

### 第一批基础模块改动

从 Base 的 P10 开始。基线 `7868390b` 上，允许复制但显式删除移动的载荷使 `result` 的右值赋值通过类型检查，实际调用却编译失败。[实现 PR #68](https://github.com/synchronized/caors-core/pull/68) 按两个分支的实际构造和赋值能力选择重载。编译期用例覆盖仅可复制的成功值和错误值，以及应被拒绝的组合。运行用例检查跨态构造抛出后仍可访问原分支并继续赋值。

[提交 1e5d986b](https://github.com/synchronized/caors-core/commit/1e5d986b) 在 Windows x64 MSVC 19.41 共享 Release 和单线程 Emscripten 静态 Release 上均通过 `caors.error`。Windows 实际运行 10 个用例、70 个断言。同一提交的 [Linux 常规 CI](https://github.com/synchronized/caors-core/actions/runs/47654482161) 六项均通过，覆盖 GCC 与 Clang 的共享和静态 Release，以及 Clang ASan、UBSan。此证据覆盖 B-ERR-04 的跨态保证；其他 Base 原语按各自验收项推进。

Platform 的 [P11 原型](../records/2026-12-06-greenfield-p11.md)在 Linux 上复现了单次跨页提交失败后，部分页面已经可写。首版采用[任务内 arena 失败契约](greenfield/memory-containers.md#6-arenam-arena)，原型已用 PMR 容器验证。[实现 PR #69](https://github.com/synchronized/caors-core/pull/69) 将页操作、释放诊断和任务内 PMR 资源接入生产模块。初版原生后端覆盖 Windows 和 Linux，其他目标预留时返回不支持。

[P13 句柄原型](../records/2026-12-06-greenfield-p13.md)已复现两个容器手填相同编号导致的错误命中，并验证共享 Runtime 自动取号、槽位退休及插入失败恢复。首版采用 Runtime 自动取号。[实现 PR #70](https://github.com/synchronized/caors-core/pull/70) 接入正式容器，并为固定块池和分级池增加显式归还全空 chunk 的 `trim()`。

[P19 身份原型](../records/2026-12-07-greenfield-p19.md)验证 GUID 取熵失败，以及并发登记新名称时的预算和地址稳定性。[PR #72](https://github.com/synchronized/caors-core/pull/72) 接入 Platform 系统熵和 UUIDv4。

[P14 所有权与冻结](../records/2026-12-07-greenfield-p14.md)确认多重继承的完整对象析构与内联、堆存储移动。[PR #71](https://github.com/synchronized/caors-core/pull/71) 已隔离公开的可写借用，私有追加缓冲继续直接冻结。

七个实现 PR 的同一候选构建、安装包与场景存取验证见[基础模块集成记录](../records/2026-12-07-foundation-integration.md)。

原始存储 `memory_block` 的公共头、类型、实现和测试已迁至 Memory。Core 字节缓冲、擦除存储及 Diagnostics 通过 Memory 公共入口使用它，手动接管时一次交出完整释放描述。[裸内存句柄](../reference/memory.md#memory_block)

## 组件入口与目录迁移

安装组件验证链接和运行；下表单独追踪公共头、实现与类型归属。每批迁移一起更新仓内调用方、测试、安装消费和升级映射，再复查旧路径及依赖方向。公共头的分目录取舍见[目录与构建组织](greenfield/architecture.md#20-目录与构建组织)。

| 范围 | 本批复核的物理边界 |
| --- | --- |
| Base、Containers | Base 原语已有隔离编译测试。槽位表、字符串、标准容器别名和 small_vector 已归 Containers。字符串和动态数组额外提供根命名空间短名，安装消费测试检查其与模块类型相同。 |
| Memory、Core | 裸块、作用域 Arena 和字节预算已归 Memory，字节缓冲与擦除存储归 Core。分配器、默认 PMR、普通堆及标签统计已归 Memory。Memory 的公共头和实现文件分别平铺在 `include/caors/memory/` 和 `src/caors/memory/`。 |
| Identity | 六个公共头已平铺在 `include/caors/identity/`，内部编号表位于 `src/caors/identity/runtime/`。GUID、驻留名称、声明名称与 GUID 的 traits 均已迁至 Identity，保留根命名空间的 `guid` 和 `string_name` 用法。模块私有编号与显式共享登记已接入正式 Runtime。 |
| Meta 注册 | 类型、枚举及批量注册 DSL 已归入 `meta::registration`，公共注册头与公开类型均由 Meta 提供。调用者可通过[类型注册指南](../guides/type-registration.md)选择聚合头或单项入口。[安装消费验证](../records/2026-12-07-foundation-integration.md#meta-注册接口与安装消费) |
| Data | 值树、稳定身份序列、构建器、数值转换、Path、Patch、Diff 的公共头、命名空间及相关实现已归 Data。序列化和 Meta 消费新入口。[Data 参考](../reference/data.md) |
| Platform、Math、Events、Diagnostics | 平台与数学已有各自顶层目录；数学反射适配已归 Integration，纯 Math 和编辑器可分别请求组件，[安装消费和存档恢复已复验](../records/2026-12-07-foundation-integration.md#数学反射与存档恢复)。同步信号、订阅视图、连接和派发器已归 Events，可独立请求该组件。Diagnostics 日志已有独立目录。 |

## 开发顺序

| 阶段 | 工作与依赖 | 完成的判断依据 |
| --- | --- | --- |
| 1. 模块依赖与独立消费 | 从 v0.9.0 采集公共头、私有头、跨模块 detail 与 CMake 传递依赖。做 P00，验证组件独立消费与唯一 Runtime 能否共存。 | 安装后的 Base、Memory 消费工程无需 GLM；Math 消费工程取得正确配置；静态构建验证单宿主消费；共享构建验证宿主和两个动态库在使用同一份 Runtime 时观察到相同的默认内存资源与身份域。故意加入的禁止依赖能被检查发现。 |
| 2. 高风险契约原型 | 在 P00 基础上做 P01 分配器自举、P02 嵌套分配传播、P03 跨库类型身份、P04 动态库代码寿命、P05 续体预约与关闭。P02 依赖 P01，P03 依赖 P00 和 P01，P04 依赖 P00 和 P03。P00 完成后即可单独推进 P05。 | 记录正常路径、反例、失败注入、替代方案及成本。用现有实现作对照；P00–P05 的结果与取舍经评审后，再冻结相应契约。 |
| 3. 基础模块归位 | 按已验证的边界调整 Base、Platform、Memory、Containers、Identity、Core。分别落实原始内存、对象所有权与轻量身份接口的归属。 | 检查公开头与链接依赖；用嵌套分配、过对齐、OOM、跨库释放、对象析构和身份冲突用例复验，迁移仓内消费者。 |
| 4. 数据、数学与运行模块 | 在基础接口上迁移 Data、Math、Events、Diagnostics、Execution；随后对齐 Async 和 Jobs。数据值模型先于格式定稿，投递与关闭契约先于异步组合定稿。 | 验证 Patch 原子性、数学约定、回调重入与注销、队列拒绝时的所有权、关闭与取消竞争、作业依赖可见性和 Web 单线程推进。 |
| 5. 反射、序列化与适配 | Meta 内聚注册 DSL；按 Data/Meta 边界整理 Serialization 的 Format、Schema、Native。将数学注册、事件投递、异步等待作业等组合放入对应 Integration 适配器。 | 独立工程可在无需 Meta 的条件下读写逻辑值和迁移 Schema；原生 Plan 验证注册代、代码寿命与恢复失败行为。每个适配器可按需消费。 |
| 6. 整版验收与发布准备 | 贯通仓内示例、迁移旧入口、更新参考和安装消费工程，按版本范围复验平台、生命周期、性能与交付物。 | 从宿主注册类型、编辑和保存数据，到作业完成、排空并卸载模块，完整链路可复现。把最终 SHA、测试、基准及限制写入验收记录。 |

## 已定方向与验证安排

[架构决策记录](greenfield/architecture-decisions.md)给出三项修订的理由和替代方案。实施时按以下阶段取证。

| 阶段与原型 | 要验证的行为 | 尚待确定 |
| --- | --- | --- |
| 4–5 · P12（ADR-001） | Data 区分 f32/f64，支持 NaN/Inf 和带显式 payload 路径的 Tagged 值。验证逻辑相等与哈希、局部 Patch 失败原子性，并用固定格式样本验证无损往返或明确拒绝。 | [P12 记录](../records/2026-12-07-greenfield-p12.md)验证原生浮点经两种自描述格式往返及标签失配回滚。按 V-S06 验收逻辑值。已复验[256 层读写、Patch 与释放](../records/2026-12-07-foundation-integration.md#值树深度与小栈读取)。Diff 的预算入口、超限与重试已完成[专项复验](../records/2026-12-07-foundation-integration.md#四项契约的专项复验)。 |

V-D01 已确定由 Data 在文本值和记录字段进入时检查 UTF-8；JSON 和 MessagePack 在读写边界独立检查。游戏处理失败，原始字节使用二进制值。[Data 参考](../reference/data.md)

Math 的受检计算已覆盖向量与四元数归一化、正交和透视相机参数、视口正反投影及齐次除法检查。透视相机允许用正无穷表示无限远面，编辑器与渲染器共用同一约定。[数学参考](../reference/math.md)

P15 的 Events 队列已落实整批边界、满载拒绝、关闭后排空或丢弃，以及监听异常后的余项恢复。公共事件支持宿主声明队列和插件加载时显式绑定，同名私有事件使用各自的派发器。Diagnostics 已接入同步日志和预分配缓冲，覆盖禁用、重入丢弃、满载、异常与宿主主动消费；Memory 的调试资源已可通过 Integration 接入日志，见[分配观测复验](../records/2026-12-07-foundation-integration.md#内存分配观测与日志接入)。三种执行器可通过 Integration 交付完整工作项区间，游戏可嵌套同线程作用域，见[任务区间复验](../records/2026-12-07-foundation-integration.md#执行器任务与作用域计时)。Diagnostics 的累计计数器和手动队列开关追踪的同机对照见[计数与追踪开销复验](../records/2026-12-07-foundation-integration.md#诊断计数与手动队列追踪开销)。[日志参考](../reference/diagnostics.md) · [事件参考](../reference/events.md#dispatcher)

Jobs 已接入沿依赖边跳过失败后继的行为。自动调度、宿主协助、整图取消和关闭后排空的覆盖见[节点失败与关闭排空记录](../records/2026-12-07-foundation-integration.md#jobs-节点失败与关闭排空)。节点临时内存、固定分块归约及作业图尾延迟见[验收记录](../records/2026-12-07-foundation-integration.md#jobs-节点临时内存与归约)。

## 基础模块已确认契约

| 场景 | 游戏侧可依赖的行为 |
| --- | --- |
| 宿主、插件与存档竞争名称额度 | 同一 Runtime 共用非空名称条数和文本字节额度。已有名称与空名始终可取。存档默认只查，显式允许新增时与插件注册遵循同一额度。 |
| 宿主及插件登记内存标签 | 两者共用运行时条数和单名长度上限。必需入口报告失败，可恢复入口返回具体错误，已登记名称、标签 0 和两个 Identity 内建标签始终可取，只有自定义标签计入额度。[标签与分配归属](../reference/memory.md#标签与分配归属) |
| 场景卸载时的字节预算 | 场景停止接收新额度申请，已有凭证随任务完成或取消归还。[预算用法](../reference/memory.md#字节预算) |
| 长时间运行时读取标签统计 | 分配、释放次数各按 64 位独立累计，达到上限后读数表示至少这么多次。宿主与插件重新编译后使用同一布局。 |
| UUIDv4 取熵失败 | 唯一生成入口 `guid::v4()` 返回 `result<guid>`，调用方可取得平台错误。 |
| 通过基类句柄保存派生对象 | 仅 `owned_object` 为实际类型编号依赖 Identity，保留完整对象地址、基类视图与同一个构造入口。[组件边界](greenfield/identity-core.md#core) |
| Diff 耗尽计算额度 | 带预算的入口返回明确错误，不交付部分补丁。编辑器可选择保存快照，联机同步可稍后重试。 |
| 内存值树与存档深度 | 建树时允许超过 64 层。自描述 JSON 和 MessagePack 的读写双方各自按次设置深度预算，默认 64 层，最高 256 层，根算一层。 |

16 个模块与九个适配器已完成首轮核对。纯反射使用 `caors::meta`，复用 Data 的路径、身份序列和数值规则。数学存档通过 Integration 的 `math_serialization` 接入。详见[消费验证](../records/2026-12-08-v010-module-audit.md#决定落实与消费验证)。

## 候选能力的延期条件

以下能力均移出 v0.10.0 的验收范围，不阻塞本版。首轮实现差异见[模块核对记录](../records/2026-12-08-v010-module-audit.md#集中讨论事项)。

| 延期能力 | 原因 | 恢复条件 |
| --- | --- | --- |
| Base 通用受检算术、作用域清理工具，Core 的 `function_ref` | 现有调用点可用局部边界检查、RAII 和已有回调表示 | 出现可复现的游戏调用场景，说明重复的检查、清理或回调借用约束 |
| Platform 的 CPU/缓存拓扑及线程绑定 | 当前调度只用可用处理器数量 | 出现需要按拓扑调度或绑核的负载，并取得多处理器组测试环境 |
| Containers 的 `static_vector`、`ring_buffer` | 暂无游戏调用方需要固定容量序列或环形 FIFO | 提供实际调用点，说明容量上限、满载时的处理，以及现有容器无法满足的约束 |
| Data 将整棵值树深复制到指定内存资源 | 现有游戏场景可共享不可变值 | 出现两个寿命独立的持久资源，需验证原资源释放后副本仍可用 |
| 特殊浮点值的可配置接受策略 | 现有格式按各自规则处理特殊值 | 取得确需切换 NaN 或无穷值处理规则的下游格式样本 |
| 保留并原样写回未知字段 | 当前读取可拒绝或显式跳过未知字段 | 提供旧编辑器修改新存档时必须保留未知字段的往返样本 |
| 迁移图自动选路 | 当前游戏显式指定相邻快照迁移链 | 出现具有多条升级路径的真实版本图，并确定歧义的处理规则 |

## 版本收口前的剩余工作

[候选 818cb896 的本机验证](../records/2026-12-07-foundation-integration.md#同一候选提交的场景宿主与安装消费)已覆盖宿主读档、恢复、任务排空和 Windows DLL 卸载，以及 Windows clang-cl 协程帧、静态与共享安装消费。

1. 在同一候选提交复核 Linux ASan 插桩及运行结果。对照 v0.9.0 汇总同机性能数据，并标明高波动样本的限制。
2. 功能合入后确定发布 SHA，完成版本元数据、源码归档、校验和、公开下载复核。[版本范围](../versions/v0.10.0.md) · [发布清单](../checklists/release-readiness.md)

## 其余待决事项

- 按 P11–P19 在相关模块实施前核对虚拟内存部分失败、容器句柄、冻结后的可写别名、观测开销及数学约定。P20 的扩展按真实负载决定。每项记录采纳、沿用现状或延期的依据，延期注明影响、原因与恢复条件。

每阶段把实际命令、环境、提交和结果写入实施记录。目录迁移用依赖检查验证，行为变化用失败与边界用例验证，性能结论用同机对照验证。v0.9.0 的[发布验收](../records/2026-12-06-v0.9.0-acceptance.md)作为比较起点。
