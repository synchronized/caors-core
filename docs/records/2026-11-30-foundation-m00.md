<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Foundation M00 首批审计记录

## 范围与环境

2026-11-30 启动 M00，源码基线为 `ee680d5e4bd2468e67cc7f8834d066513f3e0032`。
实施分支为 `feature/foundation-redesign`；接入设计的提交为 `1bbc03f1`，未修改产品实现。
Windows x64，Visual Studio 2022，MSVC 19.41.34123.0。基线依赖清单锁定 Catch2 3.15.0（`6ee0826d`）和 ctrack 1.1.0（`6dfa9b0e`）。
本记录保存 M00 的盘点、平台基线和原型子项证据；各项验证均以其实际提交和配置为准。

## 文件清单与迁移审计

[跟踪文件清单](foundation-m00-inventory.csv)固定在上述源码基线。初次盘点覆盖
`include/caors`、`src`、`tests`、`examples`、`benchmarks` 和 `cmake` 的 597 个文件。
随后补入根 CMake 入口与 presets、四个 CI 工作流、三个辅助脚本以及 `vendor` 的两个自有入口。
按这些路径与 `git ls-tree -r --name-only ee680d5e` 比对，共 608 个文件，每个路径恰有一行。
第三方源码、构建产物和未跟踪附件在本清单范围之外；实施分支新增的代码在各批次记录中追踪。
[逐声明审计](foundation-m00-api.md)单独维护源码位置、具体消费者和迁移条件。

[需求追踪表](foundation-m00-requirements.csv)覆盖原始架构需求 CR01–CR14，列出对应批次、
验收场景和当前缺口。Execution、Async、Jobs 的 EV01–05、AV01–12、JV01–07
已逐项接入，并区分可复用的旧测试和新契约缺口。其他专题按来源与编号范围列在同表。

Base、Memory、Core、Value、Meta 和 Serialization 中以编号范围归档的测试族保留来源文档
及范围；原文未逐号定义的场景仍按组追踪。v0.10 验收表的 14 项均已按来源和编号接入，
其中 MRT01 对应 M04，SPT01 和 SDT、SET、SFT 对应 M05。MRT01 与早期 Meta Registry
专题的 MRT01–18 保留各自来源。追踪表另按[序列化设计](../plans/foundation/serialization.md)
的原始分组覆盖 SA01–28、SB01–28、SC01–22、SD01–55、SE01–17、SF01–18 和 SP01–20。
展开范围后共 188 个决策编号，每项均有对应验收场景或待验测试。

Meta 的 R06A–F 按来源分组追踪 MR01–17、MA01–17、MV01–23、MI01–21、MC01–30 和
MD01–24。表内保留各专题的测试族编号，并标明跨库旧层与未来冻结 Registry 的证据边界。

[旧计划去向表](foundation-m00-historical-plans.csv)与 `git ls-tree --name-only ee680d5e:docs/plans`
核对，覆盖除目录索引外的全部 46 份计划。去向用于查找迁移任务，原计划中的历史结果和延期状态保留。

| 入口 | 初步差距与处理方向 | 后续批次 |
| --- | --- | --- |
| `include/caors/meta/type_id.h`、`core/type_guid.h` | 当前运行期 ID 由共享 runtime 按 canonical 名称分配，稳定 GUID 与其分开；必须逐项对照 Native Identity，不能直接替换为名称哈希 | M01 / P01 |
| `include/caors/memory/resource.h`、`pmr.h` | 现有 allocator 使用 `uninitialized_construct_using_allocator` 构造嵌套元素，移动赋值传播源资源。迁移要保留嵌套构造，并验证不等价资源间移动赋值保留目标资源。双向 PMR 视图仍有非拥有寿命约束 | M01 / P02 |
| `include/caors/meta/value/any.h` | 当前 any 仍声明拷贝构造和赋值；目标只移动 Any 与显式 clone 存在源码迁移 | M02/M04 / P04 |
| `src/CMakeLists.txt` | 当前单一 caors 目标、caors::caors 别名、C++20；保留交付形态，逻辑模块边界另建映射 | M00/M08 |
| `tests/meta/plugin_identity`、`tests/meta/identity` | 已有身份回归可作为基线；不能替代新 Native Identity 契约原型 | M01 / P01 |
| `tests/meta/value/any_test.cpp`、`any_ref_test.cpp` | 迁移时区分现有拥有、复制与借用行为；补充不可移动对象和多继承场景 | M02/M04 / P04 |

上表记录基线时的初步判断。Object 与 Plugin 的实际删除范围及替代验证见本页后续批次。

### 公共头依赖扫描

对跟踪的 228 个 `.h` / `.hpp` 公共头提取显式 `#include caors/...`，
得到 [748 条包含边](foundation-m00-include-edges.csv)。以头文件为节点执行强连通分量检查，
发现两组相互包含：

- `meta/type.h`、`meta/type_ops.h` 与 `meta/ops/{container,indirect,pair,tuple,variant}_ops.h`。
- `meta/registry.h` 与 `meta/detail/registry_templates.h`。

这是文本包含关系，尚未展开预处理条件，也不等于编译错误；后续 M04 必须重新设计边界，
并继续用公共头独立包含测试核实。唯一不在跟踪头清单中的目标为 CMake 生成的 `caors/version.h`。
扫描未覆盖宏生成 include、标准库及外部依赖，不能据此宣称完整模块图无环。

另用 Clang 的 Windows x64 MSVC 目标对基线的 228 个头执行 C++20 预处理。
在同一翻译单元包含所有跟踪头，用 `-E -dI` 保留生效的 include 指令，按行标记还原发起包含的文件。
共享库消费配置和定义 `CAORS_STATIC_DEFINE` 的静态配置各得到 229 个 CAORS 头、749 条不同的内部直接边。
两种配置均命中上述 748 条边，额外一条是生成头 `caors/version.h` 包含 `caors/export.h`。
先前标记为待解析的 `plugin_binary.h` 依赖也定位到该生成头。两个包含环在这两种配置下都存在。
Web 另用 Emscripten 5.0.6 的 `em++ -std=c++20 -fexceptions -DCAORS_STATIC_DEFINE -E -dI`
复查同一组基线入口，得到相同的 229 个头和 749 条边。

Linux x64 使用 Clang 的 `x86_64-linux-gnu` 目标，配合 Debian bookworm 的 glibc 2.36
与 libstdc++ 12.2 头文件，复查共享和静态两种配置。随后在 Windows x64、Linux x64
各自的共享与静态配置，以及 Emscripten 单线程静态配置下，对每个基线头及生成的版本头
分别执行 C++20 预处理。五种配置各检查 229 个独立入口，分别合并直接包含边并逐对比较，
均得到相同的 749 条边。此项只检查这五种配置中的 CAORS 头文件依赖。Linux 原生构建与
运行证据另见下文。

608 项均已给出文件级迁移方向和批次。`REMOVE` 表示迁移完成后的删除方向，
尤其 PMR 视图必须等全部消费者迁移和 P02 通过后才可删除。

### Meta 与 Runtime 的迁移条件

旧 `runtime` 直接拥有 Registry 与 context，`runtime::instance()` 提供默认实例。
Registry 的内部状态维护指向同一记录的原生类型、名称和 GUID 索引。
M04 的失败测试要在一次构建期间分别触发不同索引的冲突，并证明调用者继续从先前发布的
Generation 读取完整记录。P01 跨 DLL 身份验证与 Registry 发布属于两个独立验收项。

容器 traits、能力模型、`any_ref` 和可写视图由模板共同组成。迁移时须保留集合元素、
属性及方法返回值的真实拥有者，同时检查对象移动或容器扩容后的借用有效期。
只转发其他头的入口也列入文件清单，删除前要检查独立包含及安装消费者。

### Result 的逐 API 审计

以 `ee680d5e` 的 `include/caors/result.h` 为准，在 Windows x64 用 Clang 23 的 C++20
语法树提取并对照源码，共 32 个显式声明，包含主模板、void 特化、别名与重载。
下面按语义合并重载。M01 的目标见[Base 契约](../plans/foundation/base.md)。

| 旧声明 | 去向 | 已查调用点与迁移条件 |
| --- | --- | --- |
| `result<T,E>`、`result<void,E>` | REPLACE | 当前通过 `bool(status)` 表达状态，非 void 同时构造 T。目标以互斥分支表达成功或失败；验证不可默认构造 T、仅移动 T 及构造抛出。 |
| `value_type`、`error_type` | RETAIN | 保留两种特化的类型信息。用编译期断言检查 void、值类型和自定义 E。 |
| `status`、`value` 数据成员 | REMOVE | `serialization/interfaces.cpp` 使用 `parsed.status` 和 `parsed.value`，持久引用示例直接读取 `json.value`。先按分支迁成 `error()` 和解引用；逐处识别写入状态后仍持有值的代码。 |
| `succeeded()`、`failed()`、`has_value()`、`operator bool` | REFACTOR | 查询统一依据当前活动分支；现有 `tests/error/result_test.cpp` 覆盖成功和失败，旧便利查询的调用者优先迁移到 `has_value()` 或布尔判断。 |
| `error()` 的 const/非 const 重载 | REFACTOR | 目标仅在失败时可取 E。现有测试对成功的非 void 和 void 均调用 `ok.error()`，须改为验证成功分支，错误路径继续验证 domain 和错误码。 |
| `operator*`、`operator->` | RETAIN | 保留解引用的 cv/ref 限定、成员访问和右值移动。测试先验证成功再访问；失败路径由受检查的取值接口单独覆盖。 |
| `value_or` 的 const 左值和右值重载 | REFACTOR | 成功时分别复制或移动，失败时转换 fallback。补充右值 move-only 用例及 fallback 构造异常。 |
| `ok(T&&)`、`ok()`、`fail<T,E>(E)` | REFACTOR | 将聚合构造调用迁到相应分支；创建失败不能要求 T 默认构造。错误值本身无需转为 bool 才能区分分支。 |

审计发现 MessagePack parser 在成功读出第一棵树后发现尾部字节，原先只改写
`result.status`。使用输入 `91 01 C0` 时，旧 MSVC Debug 在失败结果仍存活期间
保留 328 字节。提交 `3d0892c6` 改为返回单独的失败结果，原树在函数返回时释放；
MSVC 和 clang-cl 的 `caors.serialization.messagepack` 均通过。

在基线的 23 个 `src/caors/serialization/**/*.cpp` 翻译单元中，用 libclang 的
`MemberRefExpr` 对照被引用声明的位置，只统计声明在 `caors/result.h` 的字段，
且访问表达式位于该主源文件中。共 43 处：12 处访问 `status`、31 处访问 `value`。
MessagePack 的上述修复与多态读取迁移后余 17 处。继续迁移 JSON、MessagePack、容器
构造及 `to_value` 路径后，以相同条件复扫为零。MSVC 与 clang-cl 共享 Debug 均通过
全部九个 `caors.serialization.*` CTest 目标。这个统计不覆盖公共头里的模板表达式、
聚合初始化、其他模块及下游消费者。

提交 `8654ea45` 迁移了公共头中 JSON 字段策略读取和两个 MessagePack 读取重载的结果访问，
并修复 JSON 构造 DOM 时绕过上下文结果资源的问题。修复前，读入截断的嵌套数组时自定义
资源的分配次数为零。修复后同一测试观察到分配，返回时占用为零且目标字段保持原值；
有效输入另行检查了根对象、嵌套数组和字符串的资源。MSVC 共享 Debug 全量 86/86，
原安装前缀和新前缀的独立消费者分别 5/5。提交 `3261bf85` 迁移数学序列化、持久对象引用示例，
在 MSVC Debug 下分别运行并核对了解码结果；`caors.error` 通过仅移动值的成功和回退路径。

### Math 与 Events 的迁移条件

v0.8 的 `mat4_t::operator()(row,column)` 索引 `values[row*4+column]`，
数学 codec 按 `values` 顺序写出 16 个标量。提交 `8e475b8f` 在
[`math_codec_test.cpp`](../../tests/serialization/math/math_codec_test.cpp)中固定了一组不对称输入，
首行为 `[1,2,0,7]`，第三行为 `[0,0,1,-3]`。M05 读取该历史格式时需要把系数写入
`m[column][row]` 的对应位置。旧四元数顺序是 x/y/z/w，GLM 构造顺序应有独立断言。
旧 rect/irect 已用于 viewport 和编解码用例，目标设计未确定替代类型，其去留阻塞旧接口删除。

数学原文的 M01–M09 已在需求表中与实施批次分列。对照测试以父节点缩放
`(-2,1,0.5)`、子节点绕 Z 旋转 45° 构造世界矩阵，检查子原点的位置以及变换后两条基轴：
它们的点积为 -1.5，叉积的 Z 分量为 -2，分别固定剪切和反射。MSVC 与 clang-cl 的
`caors.math.basic` 均通过。迁到 GLM 后还要验证分解遇到剪切时的失败行为。

现有 signal 复制借用型 delegate 后调用，每一轮 emit 只访问开始时已存在的槽。
提交 `8e18f724` 以作用域清理恢复嵌套派发深度，测试让内层监听者断开自身并抛出异常，
确认捕获后重复订阅仍能复用原槽容量。两项改动通过 MSVC 19.41 与 clang-cl 23.1.6 的
`caors.events.core`、`caors.serialization.math` 专项。M02 的 owning callable 仍需处理
回调执行期间扩容的对象地址稳定性，connection 也需在 signal 销毁后安全失效。

### Tasks 的迁移条件

旧 `executor::post(task)` 按值接管任务，宿主允许同步执行。M06 的 `try_post` 拒绝时
必须让调用者保留工作，接受后也要脱离提交调用栈。这会影响依赖任务析构通知丢弃的
`submit_request`、`schedule` 和 `spawn`。改造这些调用方时，应分别检查拒绝、
接受后取消，以及其他线程在提交返回前执行完毕。

`execution_context::drain` 重启并处理队列快照，回调重新投递的工作可以留到下一轮。
线程池的 `shutdown(cancel)` 则先摘下排队任务，再等待 worker 退出。提交
`3e4e6c4d` 在单 worker 仍被阻塞时观察到队列长度为零且回调捕获仍存活，并在关闭
返回处确认已排队和已运行的两类捕获均已释放。MSVC 与 clang-cl 的
`caors.tasks.thread_pool` 各连续通过八次。外部 producer 和预留续体仍须由 P08/P10 验证。

### Serialization 的迁移条件

- `context::effective_type_context()` 在调用方未设置类型上下文时返回默认 Meta context。
  现有 schema 查询和注册也依赖运行时类型。M05 将当前类型与独立历史 Data Schema 分开：
  读取历史版本的验收场景须覆盖历史类型已从当前 Registry 移除的情况。
- `detail::owned_constructed_value` 持有具体构造结果及销毁上下文。迁移时要分别验证
  工厂失败、候选构造成功但字段恢复失败、安装到间接容器失败，以及成功交付；
  每条路径都需对账候选对象和销毁上下文。旧非默认构造和多态工厂测试可作输入样本。
- 当前 Reader/Writer 支持字典和基本标量。新逻辑协议还需要 Binary、Tagged、
  带身份的 Sequence 及对应的重复项和限额诊断。旧 MessagePack marker 测试保留作格式
  基线，P07 需另行提供完整逻辑往返和历史 Schema 样本。

### 内存资源的迁移条件

| 旧入口 | 当前消费者及约束 | 迁移与验收 |
| --- | --- | --- |
| `get_default_memory_resource`、`set_default_memory_resource` | allocator、block、small_vector 的回归及内存和 Meta 基准会更换或观察默认资源 | M01 将普通默认构造绑定 Tag0；基准改为显式注入统计资源，保留修改标准 PMR 默认值的反例测试 |
| `allocate`、`deallocate`、`allocate_block` | 系统 backend 示例按大小、对齐释放，memory_block 在移动后保存原资源 | 普通堆迁移到指针释放；PMR 路径继续使用匹配的大小、对齐和资源。先标出调用点属于哪条路径再改签名 |
| `allocator::construct`、`make`、`destroy` | 现有实现向嵌套元素传 allocator；构造抛出时由原资源释放裸块 | M01 保留异常路径，覆盖 pair 两个元素的资源及不等价资源的移动赋值 |
| `stack_resource::mark/rewind/trim`、`monotonic_resource::reset` | Meta 的 temporary_memory_scope 与序列化的 scratch_memory_scope 对 stack_resource 建立回滚范围，既有测试还检查 rewind 释放大块 | M02 迁移两个作用域并测试 LIFO、线程退出、外部块及异常路径；按新约定分别检查 reset 后可复用与 release 后已归还 |
| `fixed_block_pool`、`size_class_pool` | 仓内有资源策略与 size class 专项测试，pool_bench 覆盖尺寸组合和容量峰值 | 保留历史负载，用标准 PMR 池复测。固定池按真实固定容量需求决定，自研 size class 在标准池存在已量化缺口时重审。两者均不阻塞通用 PMR 池验收 |
| `erased_deleter`、`memory::unique_ptr` | StringName 表和 Meta Registry 均保存带具体删除器的拥有指针 | 用稳定拥有存储迁移时，先验证不可移动对象、派生析构、模块代码与资源寿命，再删除旧持有方式 |

## Gneiss 实际边界

检查本机相邻仓库 `synchronized/gneiss`，分支 `feature/engine-module-layout`，
提交 `3395556c0e0a18f83a9886696e3546e4ac4fc0c4`。这是本地快照，未声称对应远端最新状态。
未修改该仓库；其未跟踪附件保持原样。

- 根 CMake 调用 `gneiss_resolve_granit_runtime()`，依赖入口为 `cmake/dependencies/granit.cmake`。
- `cmake/dependencies/granit_version.cmake` 默认锁定 Granit `c0bf848bdd8c19f98e85556c41047252b8e906ea`。
- `cmake/testing/check_core_boundary.cmake` 明确拒绝 `caors/` include 与 `::caors::` 使用。
- `engine/base` 保留带 CAORS 版权的身份和值基础代码；版权来源不能视为实时链接依赖。
- `engine/src/function/scene/detail/world_factory.cpp` 的 `create_native` 需要已冻结的
  Gneiss Registry，`world_deleter` 在所属线程销毁具体世界对象。
  `tests/engine/scene/native_world_lifecycle_test.cpp` 创建两个 World，验证从另一个
  World 查找实体时得不到有效句柄。M04/M05 需提供 Registry 及构造能力，
  World、Entity ID 的归属和跨 World 检查仍应由宿主维护。
- `engine/async/include/gneiss/async/scheduler.hpp` 单列 full、stopped 两类拒绝，
  提供 thread_pool 与 cooperative 两种驱动模式。`engine/async/src/scheduler.cpp`
  含 `cancel_scope` 路径。M09 需要在真实宿主证明关闭后回调已退出，并验证回到
  World 所属线程发布的边界；上述调用点仅是下游源码审计。

因此，M09 要求的 CAORS 垂直链路尚无当前接入证据，需要明确从宿主自有实现/Granit
转接到目标 CAORS 的边界，并同步处理下游架构检查。仓内迁移条件见下文。

R13 的五段验收已接入[需求追踪表](foundation-m00-requirements.csv)。场景组件、资源请求取消、
多层 Transform 和 World 线程约束均定位到上述宿主提交中的现有用例，作为迁移输入。
M09 需要将这些操作串在同一次真实宿主运行中，记录发布线程、尚未结束的操作和资源释放结果。

### 原始宿主设计的覆盖与差异

在同一宿主提交中读取 `docs/design/r09/meta-refactoring-design-v0.07.md` 和
`serialization-refactoring-design-v0.06.md`。两份文档均将历史附录与现行修订分开。
下表只使用现行章节，记录容易影响 CAORS 实施的边界。

| 原文位置 | CAORS 目标与验收 |
| --- | --- |
| Meta §1–5、§8 的类型身份、Registry 与发布 | 保持身份与登记记录分离。旧文禁止 Registry 原地动态增删。Foundation 的新 Generation 独立构建并冻结，旧使用者仍持有原快照。P03 分别验证构建失败与新旧使用者并存。 |
| Meta §6–7、§10–11 的属性、Metadata、Capability 和访问 | 对照候选写回、只读降级、稳定逻辑名称与拥有资源，再按 CAORS MRV01–12 的修订实现。宿主领域属性不进入 Base。 |
| Meta R08M 与 R09 的内存和访问寿命 | 借用不延长原生对象或模块代码的寿命。M04 需验证异线程最后释放与资源匹配，并验证失效上下文不能继续反射。 |
| Serialization R05-03/04、R07-11/12 的 root 收集 | 原文有从显式 record contract 收集的早期描述。现行 CAORS SA26 仅从 root 标记或显式 add_root 建立入口。需用已授权、未标 root 的类型验证隔离。 |
| Serialization R05-05、R07/R08 的构造、引用和路径 | 保留 Construct/RestoreInto/Replace 的不同失败保证。CAORS 提供显式解析和诊断，读取引用时的资源加载、覆盖和 World 管理由宿主决定。 |
| Serialization R08M 与 R09 的暂存和发布 | Reader 借用、候选存储及 Registry/plan_set 分别核对寿命。宿主发布新的组合后，既有读取仍使用它取得的 Registry 和计划集。 |

需求表已登记 MRV01–12。以上是源码与设计对照，M09 仍需真实宿主运行结果。

## 首批原型任务与失败标准

| 原型 | 最小工作包 | 失败标准 |
| --- | --- | --- |
| P01 | 同一宿主与两个 DLL 查询相同/不同原生类型；验证跨 TU、身份冲突与模块代码寿命；记录编译器、CRT 和导出配置 | 相同类型身份不同、不同类型静默合并、身份依赖已失效模块地址 |
| P02 | 宿主提供计数 PMR，DLL 构造嵌套容器后由匹配资源释放；覆盖异常、对齐及非传播 copy/move/swap | 资源不对称释放、嵌套分配逃逸、泄漏或对齐错误 |
| P03 | 候选记录扩容、冻结后索引借用、失败重试和跨代继承访问 | 代理错位、旧代被改写或继承路径定位错误 |
| P04 | 拥有存储分别容纳小对象、过对齐对象和不可移动对象；验证移动、显式 clone 失败及多继承借用地址 | 移动后借用规则不明、地址调整错误、重复销毁或失败路径泄漏 |
| P05 | M04，在宿主和两个 DLL 首次访问同一能力，实际调用绑定并检查静态初始化次序 | 同类型获得不同契约，或一模块调用另一模块的绑定时使用已失效的操作函数 |
| P06 | M05，编译含共享子节点、自递归及构造绑定的计划；构造中途失败后对账 | 合法递归不能冻结、表示循环未拒绝、绑定字段二次写入或候选未析构 |
| P07 | M05，独立导出 Schema，在没有原生 Registry 的进程中用两种格式读写完整逻辑值及旧版本 | Tag、数值种类或集合身份丢失；缺失历史依赖却继续迁移 |
| P08 | M06，在有界队列满和 drain 期间分别提交新工作与已获许可的续体 | 拒绝时消费任务、接纳后丢失续体、提交栈内执行或提前报告已排空 |
| P09 | M07，深层同步完成的 await 链与挂起后恢复分别核对帧资源和销毁次数 | 栈深随链长增长、过早析构或最终帧未释放 |
| P10 | M07，在完成早于注册、注册期间完成、外部取消和关闭四种次序下记录回调与恢复次数 | 重复恢复、回调失联或所属运行时关闭后仍有未收回的生产者 |
| P11 | M07，用菱形 DAG 检查前驱写入可见性，取消覆盖已开始及未启动节点，并使用有限 pump 推进 | 后继读到旧值、节点无终态、手动驱动不能排空或长期饿死其他工作 |
| P12 | M08/M09，在浏览器单线程按事件循环驱动 Execution、Async 与 Jobs，关闭后核对余留回调和分配 | 需要后台线程或阻塞等待，跨事件循环恢复失败，或关闭期间访问已销毁的域 |

P01–P04 的原型范围和实测结果见下文。

### P01 显式共享身份与登记失败

[身份原型](../../tests/core/native_identity_boundary/)由一个登记 DLL、两个调用 DLL、一个宿主组成。
宿主启动 12 个线程从三个模块同时登记同一类型，检查返回同一个非零 ID。
显式声明控制参与范围，编译期检查覆盖未声明类型、指向未声明类型的指针及 lambda。
原型按类型结构组合键：原子编码含字节长度，指针编码保留目标 cv，pair 编码保留两个类型参数的次序。
顶层 cv/ref 规整后身份相同。注册表拥有键文本并在单一临界区内检查 GUID、大小、对齐和 ABI 标记。

同键布局或 GUID 不一致和异键重复 GUID 均被拒绝。对首次表扩容注入 bad_alloc 后，
另一键可用同一 GUID 重试，取得 ID 1。Windows x64 的 MSVC 19.41 与 clang-cl 23.1.6 共享 Debug 均通过三个用例。
构建目标为 `caors_identity_boundary_test`，CTest 名称为 `caors.core.native_identity_boundary`。

进程退出子项在独立进程先登记 `atexit` 回调，再首次使用原型身份表。
退出回调再次登记第二个已存在的类型键，要求得到此前的 ID。测试与原型 Runtime 实现在同一模块，
使逆序退出可观察。原型惰性创建进程寿命表，在静态析构阶段继续保留条目。
宿主仍须保活 Runtime 代码。MSVC x64 共享/静态 Debug 与 clang-cl 共享 Debug 的
`caors.core.native_identity_exit` 通过，两种共享配置也通过宿主与两 DLL 的身份专项。

提交 `73f4fdd9` 将原型的类型键和非空 GUID 分别索引。已有类型用借用文本查询，新条目的
拥有型键与两个索引使用同一 PMR。测试逐次在新长键登记所经的每个资源分配点抛出异常，
每次先核实已有 ID，再用另一个键和原 GUID 登记并取得连续 ID，最后以原键和空 GUID 重试。
同键重复查询未触发资源分配。MSVC 共享 Debug、Release 及 clang-cl 共享 Debug 的
身份边界与进程退出专项均通过。[规模基线](../../benchmarks/results/2026-11-30-windows-msvc-native-identity.md)
给出 64、1024 和 8192 项时的首次登记和重复查询成本。

组合键原型已能表示常见的 `pair<const K, V>`。最外层的 cv/ref 规整，内部实参各自编码：
`pair<const T, const volatile T*>`、可写键和指针自身带限定符的组合具有不同键。
宿主和两个 DLL 的新用例在 MSVC 共享 Debug 下编译链接通过，跨库取值断言留待阶段运行。

M01 还需接入 CAORS Runtime 及实际 traits，确定内置类型与模板、ABI 标记来源，
并验证正式运行时的退出顺序、跨平台和并发查询开销。显式键和布局相符本身无法证明类型满足 ODR。

正式 Runtime 的类型/能力身份表、字符串驻留表及其系统内存资源现采用进程寿命存储。
[独立退出用例](../../tests/core/native_identity_boundary/runtime_exit_test.cpp)直接链接 `caors::caors`，
先登记退出回调，再在主函数中创建身份与名称。回调核对旧名称的地址和双向身份查询，并首次登记另一名称及两种身份。
本机 MSVC x64 共享 Debug 全工程与静态 Debug 的 `caors_runtime_identity_exit_test` 均编译链接通过。
新用例 `caors.core.runtime_identity_exit` 的实际退出顺序和跨平台运行待阶段验收。

### P03 冻结、属性记录与继承访问

[属性冻结原型](../../tests/meta/builder/freeze_test.cpp)以构建期间的局部索引定位属性，
强制候选 vector 扩容后通过原代理改名。冻结时先在独立存储上建立名称索引和继承访问项；
重名使准备失败，旧代仍可查询，修正候选后可再次发布。两代同时存活时，逐项核对了旧属性
记录和有效索引项的地址，并从多继承对象经两步基类转换定位到声明属性的子对象。
本机 MSVC 和 clang-cl 共享 Debug 的 `caors.meta.builder` 均通过。

2026-12-01 在同一原型中为代际控制块、属性记录、长字段名和索引注入 PMR 失败。
MSVC 调试 STL 在部分空容器的 `noexcept` 构造函数中分配迭代器代理，注入失败会直接终止进程。
改为按输入范围构造记录、按已知记录数构造排序索引，再逐个重放一次成功冻结所用的全部分配点。
每个失败点均保留旧代，临时资源余额归零，同一候选可改名后重新发布。
两个读线程各自持有旧代，发布线程切换后，读线程仍可查询旧记录；最后一个读者退出后旧代释放。
本机 MSVC 和 clang-cl 共享 Debug 各连续通过 12 次 builder 测试。
此项只覆盖属性记录和固定继承图。正式 Registry 的其他记录类型、任意继承图、跨模块撤销
以及共享发布入口自身的并发同步仍待验收。

### P04 稳定对象与类型擦除存储

[存储原型](../../tests/core/foundation_storage/)包含四个运行用例。稳定对象原型用原始对象地址、
调整后的基类指针和具体类型的销毁函数管理一个 128 字节对齐、不可移动的派生对象。
测试通过非首基类读取值，检查移动构造和覆盖已有所有者后的地址，逐次核对析构与释放次数。
构造抛出时，分配的原始块已归还。

类型擦除原型分别验证内联对象搬迁和堆对象移交。可复制值能以自己为源复制，
不可复制值返回失败；复制构造抛出异常时源与目标保留原值，候选分配已释放。
复现在对应开发环境构建 `caors_core_foundation_storage_test`，运行
`ctest --preset <preset> --no-tests=error -R "^caors\.core\.foundation_storage$"`。
Windows x64 MSVC 19.41 的共享及静态 Debug 专项均通过。
Windows x64 clang-cl 23.1.6 共享 Debug 同时通过本项和 P02 标准 PMR 跨库用例（2/2 个 CTest 目标）。
首次编译时 clang-cl 将 `-Wall` 解释为 MSVC 风格的全警告，包括 C++98 兼容性诊断；
修正 CMake 前端选项传递后以 `/clang:-Wall /clang:-Wextra` 和严格警告配置复验。

32 字节仅用于触发原型的两条存储路径。M02/M04 仍需验证生产实现的借用失效、
Meta 描述符与跨 DLL 操作函数寿命，并据基准确定内联容量。

对照 Gneiss 快照 `3395556c` 的 `core-refactoring-design-v0.07.md` 现行 R07/R08 修订：
复制操作可以为空，traits 只能禁用不可靠的复制。旧 Meta 对可识别的序列、集合等类型递归检查元素，
却跳过了容器自己的复制构造约束。现增加[只移动序列用例](../../tests/meta/sequence/sequence_test.cpp)，
用可复制的 int 元素隔离容器自身的限制。对同一测试翻译单元使用 clang-cl 语法编译，
旧头触发已删除的容器复制构造，修改后的头编译成功。MSVC 共享 Debug 严格构建也已完成，运行断言待阶段验证。
M02/M04 仍需在正式存储和 Any 上验证可选复制操作与失败协议。

### P02 标准 PMR 跨库子项

在 Windows x64、MSVC 19.41、Debug、动态 CRT 下，独立构建
`tests/memory/pmr_boundary` 的生产者 DLL 和宿主。DLL 用宿主资源构造一行含两个长字符串的
PMR vector/pair，宿主析构容器，逐块核对释放指针、大小和对齐。另测不等价资源间移动赋值，
目标容器和两个字符串均使用目标资源。逐次令长字符串的载荷分配抛出 bad_alloc，异常返回后
宿主资源无活动分配。`ctest --test-dir build/m00-p02 -R caors.memory.pmr_boundary --output-on-failure`
通过，日志为本机 `build/m00-evidence/p02-payload.log`。

首次对所有分配逐次注入失败时，MSVC 调试 STL 在第一个 16 字节代理分配抛出异常后终止了进程。
该次构造经过 noexcept 接口，不能假设所有 STL 内部分配失败都能被调用方捕获。
回归用例限定在可抛出异常的字符串载荷增长（本例至少 256 字节）。M01 仍需验证目标 CAORS
allocator、固定默认资源、过对齐、跨标签等价和其他工具链，并明确调试 STL 的失败行为。

在同一跨库用例中随后加入了候选 allocator。它保存非拥有 PMR 指针，通过
`uninitialized_construct_using_allocator` 向 pair 的两个字符串传递资源。DLL 构造容器，
宿主验证普通复制转到固定库资源、指定资源的复制使用指定资源、普通移动继承源，
不等价资源间的两种赋值均保留目标资源。临时替换标准默认 PMR 后，普通复制仍使用库资源。
两个等价资源视图交换容器后缓冲地址随值交换，容器的资源各自保留。
另外覆盖 128 字节对齐和第二次字符串载荷分配失败后的清理。
MSVC 19.41 与 clang-cl 23.1.6 的共享 Debug 专项均通过。这里使用固定的 new/delete
资源与测试用等价视图；生产 Tag0、原始 Tag 的统计归属及跨标签释放仍待 M01 验证。

随后扩展固定槽位的观察资源，将分配来源标签与指针、大小、对齐一起记录。同一 backend
的两个标签可以交换来自 DLL 的容器 buffer，交换前后各标签的活动字节不变。在宿主析构时
确实发生跨标签释放，两份余额均归零。相同标签名在不同 backend 的视图互不等价。
MSVC 和 clang-cl 共享 Debug 的 `caors.memory.pmr_boundary` 通过。该定长测试账本用于
验证归属规则，生产分配头布局、跨线程统计和标签登记仍待实现。

### Object 与 Plugin 的仓内消费者

按[Core 迁移契约](../plans/foundation/core.md)与上述宿主调用点确定归属。具体对象的稳定拥有、
基类视图和析构操作留在 CAORS Core/Meta；世界实体的分配、句柄索引、延迟销毁由宿主负责。
基础动态库加载和同 Runtime 的跨 DLL 验证留在 CAORS；插件发现、清单依赖拓扑、
宿主扩展协商及运行期卸载管理退出 Foundation 公共面。文件级替代和删除条件已写入清单。
这些决策只确定迁移去向，实际删除须等下面的消费者完成迁移。

`manager::bind_guid` 先查对象是否归本 manager 所有，再委托 `object_index::bind`
同时写入两个方向。后一个方向分配失败时，原实现撤回前一次插入；[索引回归](https://github.com/synchronized/caors-core/blob/43bf84468358aa6f0046125aadbf1459f1f14a9d/tests/object/index/index_test.cpp)
以一条已存在的绑定作对照，逐个注入第二条绑定的分配失败，验证两侧查询、重试与资源余额。
宿主迁移还需区分两个时刻：`destroy_later` 成功入队后立即解绑并移出活动表，
`flush_destroy_queue` 才实际析构对象。队列插入失败时原对象继续可查。

- `src/caors/serialization/polymorphic.cpp` 在写入派生对象时检查基类关系，再查
  `object_factory_capability`。M05 将该路径迁移到显式序列化计划时，要同时覆盖缺失工厂、
  类型不匹配和动态 GUID 往返。`include/caors/object/serialization.h` 另有对象 manager 与外部引用的适配，
  其中持久 GUID 和进程内整数 ID 的表示须分别迁移。
- `src/caors/plugins/plugin_manager.cpp` 加载时把 DLL 租约绑定到 Registry 层，
  初始化时发布该层。卸载时检查清理结果、活动调用和租约数量。M04 改用不可变 Generation 时，
  已发布的回调必须在对应代码有效期内可调用；旧卸载流程的删除条件包括替代这项寿命保证。
- `src/caors/plugins/registration_scope.cpp` 的清理会断开事件、取消请求。任务已接纳的
  callable 仍可能引用插件代码。M06/M07 的 drain 验证应覆盖“已取消但回调仍存活”，
  并在宿主释放代码前证明最后一个回调已清理。

对照 `plugins/registration_scope.h`、实现及 `tests/plugins/scope/registration_scope_test.cpp`，
下列入口随宿主卸载策略迁出 Foundation，删除前分别满足对应条件。

| 旧入口 | 仓内消费者与删除条件 |
| --- | --- |
| `plugin_registration_scope` 的构造、析构和禁用复制移动 | `plugin_manager` 在稳定的 node 地址创建 scope。替代宿主必须让 owner 和 host 活到最后一次清理结束。 |
| `publish_service` | scope 测试发布借用服务，清理后查询为空。迁移时核实同 owner 的服务全部撤销。 |
| `track(events::connection)` | 现有测试在清理前后各广播一次并检查调用次数。替代连接必须在代码释放前断开。 |
| `track(tasks::request)` | holding executor 的测试断言取消计数及 `pending_task`。后续需在执行器仍持有 callable 时保持模块存活，待释放后再验证卸载。 |
| `record_plugin_owned_value`、`release_plugin_owned_value` | scope 测试保留一个需插件析构的值，检查 `plugin_owned_value` 阻止原因。迁移需证明最后一个值的具体析构函数执行完毕。 |
| `cleanup`、`result`、`plugin_cleanup_result` 各字段及 `can_unload` | 当前第一次清理后缓存诊断；manager 读取清理结果决定是否卸载。宿主替代需保留重复清理的计数语义，并独立验证服务、事件、请求与擦除值的寿命。 |
| `plugin_unload_blocker`、`operator\|`、`has_blocker` | manager 单独处理 `pinned_process`，scope 汇总 `pending_task` 与 `plugin_owned_value`，用 `none` 表示无标志。宿主诊断需区分这三类阻止原因。 |

另核对 `plugin_binary::library_lease`、`plugin_library_lease::bind`、
`plugin_manager::unload` 和 [DLL 协议测试](https://github.com/synchronized/caors-core/blob/cec54f1c/tests/plugins/protocol/plugin_binary_test.cpp)。
旧层通过 `attach_lifetime` 持有动态库；释放二进制对象后，记录所在层仍可保活代码。
迁移时须为旧代读者、正在执行的调用、尚待析构的值分别确定代码拥有者。
`use_count` 只能描述当时的租约数；固定的旧层计数不能移作新 Generation 的卸载条件。
旧 scope 清理会跳过已终态的请求，`submit_request` 又可在执行器销毁任务包装前设置终态。
宿主迁移验收须单独观察最后一个任务捕获的析构，以及执行器退出插件调用的时刻。

### 首批删除：插件清单与依赖排序

删除前的代码与四个专用用例保存在 `4937ee5c` 的 `tests/plugins/manifest/manifest_test.cpp`。
这些用例覆盖版本范围、清单 JSON、加载与停止次序，以及缺失、冲突和环。盘点发现仓内只有这组测试
调用解析和排序接口，插件管理器直接接收库路径。上述 Gneiss 快照中也未找到这些 CAORS 接口的调用。
本批移除这两个公共头、对应实现及专用测试。继续使用清单的宿主按[插件集成指南](../guides/plugin-integration.md)自行解释原有字段。

删除后，Windows MSVC 共享 Debug 构建和 CTest 通过 85/85（此前 86 项包含清单专测），
其中 `caors.plugins.protocol` 仍实际加载测试 DLL。安装消费工程包含 `caors/plugins.h`，
在编译时检查两个旧头均不可见。全新安装和迁移安装前缀后各通过 5/5 项消费测试。

### Object 持久 GUID 引用迁移

在 `e2b2ce07` 运行旧持久引用示例，得到 `{"leader":"6013549d-91f7-409b-b92e-103df42c0c6a"}`。
[新示例](https://github.com/synchronized/caors-core/blob/1d2c6743799c75db5b4da5fbe38adc7f0cd5c0a7/examples/object/persistent_reference.cpp)使用普通反射字段和宿主对象表，读入该文本，
找到对应玩家并写回相同内容；移除玩家后查找得到 `not_found`，空引用读回成功。
旧指针字段的回归使用宿主提供的 GUID 回调，验证对象图中重复引用、空元素及失效目标。
本批删除 `make_persistent_object_ref_resolver(manager)`。运行期整数 ID 适配和多态对象工厂另行迁移。
Windows MSVC 共享 Debug 的 CTest 通过 85/85，clang-cl 共享 Debug 的
`caors.serialization.object` 专项通过。两套工具链均实际运行新示例并成功退出。

### 运行期引用及旧 manager 工厂退出

宿主以整数 ID 提供通用外部引用回调。对象图回归固定输入 `[17,29,17,0]`，验证重复 ID 解析到
同一对象、零值读为空指针、目标删除后读入返回 `not_found`。对象编解码头可独立包含，已移除
manager 的引用解析器与多态工厂适配；寿命示例直接通过 manager 验证类型化句柄在销毁后失效。

在 `2b3d006f` 的生产代码中，多态工厂配置只有声明与访问器，序列化执行路径没有调用它。
本批删除该配置，同时验证实际使用的构造策略、多态读回和资源释放。MSVC 共享 Debug 全量
CTest 通过 85/85；使用新头文件与库的安装消费及迁移前缀消费各通过 5/5。上下文布局变化要求下游重新编译。

### 既有多态对象的字段访问

删除旧工厂能力检查后，仓内序列化实现不再包含 `caors/object/` 下的头文件。
多态对象与拥有型引用的测试通过普通注册声明父类。多继承回归从非零偏移的基类引用访问派生字段，
覆盖 JSON 读写和显式注册表的 DOM 读写；缺少真实 C++ 动态类型记录时，读入在修改字段前失败。
Windows MSVC 共享 Debug 的 CTest 通过 85/85，clang-cl 共享 Debug 的
`caors.serialization.polymorphic` 专项通过。

### 对象管理器与 GUID 索引退出

删除前的实现与专测保存在 `43bf8446`。此时 CAORS 的序列化实现已无 manager 消费者，
Gneiss 的上述快照也没有包含这两个公共头或调用这两个 CAORS 类型。剩余自有示例和跨模块测试
改用宿主活动对象表。[所有权示例](https://github.com/synchronized/caors-core/blob/1d2c6743799c75db5b4da5fbe38adc7f0cd5c0a7/examples/object/host_ownership.cpp)提取表节点后，ID 即时失效；
释放节点后实际析构一次，跟踪内存归零。句柄回归读回原有 `{id,type}`，检查宿主按 ID 和类型解析，
类型不匹配或目标移除时返回空指针。

移除 `objects::manager`、`objects::object_index`、对应导出实现与两个专用测试目标。
Windows MSVC 共享 Debug 全量通过 83/83。全新安装和迁移前缀各通过 5/5 项消费测试，
其中编译检查确认聚合头可用、两个旧公共头均未安装。真实下游集成仍由 M09 验收。

### 插件回调、载荷析构与动态库卸载

删除前的 `plugin_registration_scope` 保存在 `ec7cda43`。只有专测直接向 scope 登记请求，
manager 创建的私有 scope 没有任务登记入口。宿主接纳跨库任务时，随排队回调持有动态库句柄。
[平台回归](../../tests/platform/callback_lifetime/host.cpp)分别覆盖取消和正常执行。取消请求立即进入终态，
此时回调仍在队列中，载荷和动态库都存活。排空队列后，两条路径均在插件内析构一次载荷，
随后宿主释放最后一个句柄；动态库卸载时观察到载荷已析构。

[协议回归](https://github.com/synchronized/caors-core/blob/711f6226/tests/plugins/protocol/plugin_binary_test.cpp)验证按插件 ABI 的 owner 撤销服务，
旧反射视图和在途调用延迟库释放期间，新查询已无法获取该服务。Windows MSVC 共享 Debug
全量通过 83/83，全新安装与迁移安装前缀各通过 5/5，消费端同时检查已删除的公共头。

### 注册层的宿主所有权

删除前 `plugin_library_lease::bind` 是 Meta 私有保活入口的唯一调用方。现在由宿主在创建草稿层时
传入 `registry_layer_options::lifetime_owner`。层拥有的注册记录先析构，随后释放宿主所有者。
插件二进制直接拥有平台库句柄，宿主可共享整个二进制对象。Meta 不再声明插件租约类型。

[注册层回归](../../tests/meta/registry/registry_test.cpp)用弱引用观察宿主资源。
detach 后查询已失效，草稿层对象销毁后旧类型视图仍保活资源，释放最后一个视图才使弱引用过期。
[协议测试](https://github.com/synchronized/caors-core/blob/cec54f1c/tests/plugins/protocol/plugin_binary_test.cpp)另外覆盖宿主释放自己的二进制引用后
通过注册层安全访问 DLL 数据，以及真实反射调用和擦除值的析构路径。
此处的旧视图继续持有层，是现有 API 的迁移保证。M04 按 [Meta 寿命契约](../plans/foundation/meta.md)
改为由宿主显式持有冻结 Registry 并独立管理代码寿命，仍需验证对应的新视图。
Windows MSVC 严格共享 Debug 全量通过 83/83，全新安装与迁移前缀各通过 5/5。
消费端在安装头和链接库之间传递宿主所有者，验证注册层释放后弱引用过期。

### 插件管理器退出

`cec54f1c` 保留了删除前的管理器、只读插件句柄和诊断实现。仓内唯一调用方是跨 DLL 协议测试。
在上述 Gneiss 固定快照的 C++ 和 CMake 文件中检索旧公共头、管理器和卸载诊断的限定名，均无匹配。
新版[协议测试](https://github.com/synchronized/caors-core/blob/24ffb5a751591d4970ca092000d69a2120dda1ce/tests/plugins/protocol/plugin_binary_test.cpp)由宿主直接加载两个模块，绑定各自的草稿，
成功后发布到同一注册表。失败插件确实在草稿里写入了一个类型，宿主能丢弃草稿并保持主表无此记录。

宿主在一次真实 DLL 方法调用期间撤销服务、分离注册层，检查旧视图失效，再放行已经进入的调用。
调用返回后释放宿主对层和二进制的引用，三个擦除值仍能执行插件析构，释放最后一个视图后
模块所有者的弱引用过期。再次加载覆盖并发查询与固定层的提前分离限制。
旧索引、重载代号、卸载诊断和只供旧管理器使用的两个注册层计数已随管理器删除。
Windows MSVC 严格共享 Debug 编译通过，全量 CTest 83/83；全新安装和迁移前缀分别通过 5/5。
检查当前 DLL 导出表，仍可找到 `plugin_binary`，管理器及两个旧计数导出均已消失。

### 宿主协议退出公共面

旧 C 入口、构建环境协商、服务表和二进制生命周期实现保存在 `24ffb5a7`。这些接口的仓内消费者
仅有宿主协议专测、跨模块夹具及安装消费工程。Foundation 现保留 `platform::shared_library`。
宿主接管兼容性协商、服务查询及清理，迁移方式见[接入指南](../guides/plugin-integration.md)。

[跨库反射夹具](../../tests/meta/module_lifetime/host.cpp)通过私有入口传入草稿层，直接使用宿主提供的观察对象记录
在途调用与析构次数。成功模块、提供 codec 的第二个模块和写入草稿后失败的模块共用一个动态 Runtime。
针对旧协议的版本拒绝、服务表与启停状态机专测随旧实现移除。阶段运行验收需重新执行
`caors.meta.module_lifetime`、`caors.meta.plugin_identity` 及 `caors.platform.callback_lifetime`。
本机 `windows-msvc-debug` 在严格警告下完成全工程编译和链接，生成测试宿主及三个 DLL。
使用同一构建的全新安装前缀，独立工程 `caors_installed_consumer` 编译和链接通过，
其编译检查覆盖已移除的公共头。本批按阶段安排仅验证编译，跨库运行、压力与平台结果待验。

### Object 类型工厂退出

`26bf26b2` 保留迁移前的专用注册、类型查询、工厂与配对销毁接口。字段序列化使用普通注册，
引用计数对象继续由 `make_ref` 绑定控制块。按运行期类型创建实例的[示例](https://github.com/synchronized/caors-core/blob/1d2c6743799c75db5b4da5fbe38adc7f0cd5c0a7/examples/object/basic_object.cpp)
和[跨库宿主](../../tests/meta/module_lifetime/host.cpp)改用 Meta 工厂，由返回的拥有值负责销毁。
[继承与工厂用例](https://github.com/synchronized/caors-core/blob/1d2c6743799c75db5b4da5fbe38adc7f0cd5c0a7/tests/object/registry/registry_test.cpp)覆盖显式父链、基类地址、分配资源和重复 GUID。

本机 Windows x64 的 `windows-msvc-debug` 共享构建启用严格警告，库、公共头独立编译目标、示例、
测试宿主与 DLL 均编译链接完成。使用全新前缀安装后，独立工程 `caors_installed_consumer` 编译链接通过，
并在编译期检查四个旧公共头均已退出。阶段运行验收仍需执行上述用例以及对象引用序列化回归。

跨库夹具随后增加最后一个工厂对象的寿命断言：宿主保留其拥有值，分离注册层并释放其他视图及库句柄，
检查模块仍存活且原始分配仍在；释放拥有值后，检查 DLL 内的具体析构恰执行一次、宿主资源余额归零且模块所有者已释放。
修改后的宿主与三个 DLL 已在同一配置编译链接，运行结果待阶段验证。

本机重新生成 Clang 共享 ASan 的 Ninja 构建图，发现三个反射夹具使用 `CXX_MODULE_LIBRARY_LINKER`。
[ASan 配置检查](../../scripts/verify_asan_coverage.py)现覆盖该规则及 Windows 路径。
完整配置通过；在临时构建图中分别移除三个夹具的 ASan 链接选项，每种路径分隔符均准确报告缺失的目标。
本次检查验证编译和链接选项，ASan 运行留待阶段验收。

## 基线执行

使用仓库包装脚本初始化 Visual Studio 开发环境：

```powershell
.\scripts\msvc.ps1 -Preset windows-msvc-debug -Jobs 1
.\scripts\msvc.ps1 -Preset windows-msvc-static-debug -Jobs 4
```

原始日志位于本机 `build/m00-evidence/windows-msvc-debug.log` 与
`build/m00-evidence/windows-msvc-static-debug.log`，构建输出不纳入版本控制。
静态 Debug 配置通过，构建失败（退出码 2）：`examples/meta/capability_facade.cpp` 实例化顺序容器适配时，`include/caors/adapters/stl_sequence_traits.h:91` 起触发 C4702，不可达代码警告被 `/WX` 转为 C2220。`resize_back_sequence` 在不带资源 allocator 的 constexpr 分支返回后仍编译后续语句，需要另行修复并复验。不是 OOM，不通过关闭警告或移除示例绕过；脚本未进入 CTest。动态 Debug 首次配置继承旧缓存 `CAORS_WARNINGS_AS_ERRORS=OFF`，发现后主动停止，不能算作通过。通过 `cmake -S . -B build/windows-msvc-debug -DCAORS_WARNINGS_AS_ERRORS=ON` 恢复严格警告后，使用 `scripts/msvc.ps1 -Preset windows-msvc-debug -Action build -Jobs 4` 复验同样失败，退出码 2，仍为上述 C4702/C2220。严格复验日志为 `build/m00-evidence/windows-msvc-debug-strict.log`。动态和静态均未进入 CTest；新契约原型尚未执行。`cmake --version` 为 4.5.1。

文档检查：`git diff --check`、本批 Markdown 的相对文件链接及 LF 检查通过；不包含锚点自动验证。`foundation-m00-inventory.csv` 覆盖上述命令返回的 597 个跟踪文件，无重复路径。

### 严格构建修复后复验

提交 `a1771d2a` 将普通序列和 forward_list 扩容时的资源构造放进互斥编译分支，
移除 Meta 测试断言后的不可达返回，并使协程测试通过异常指针触发未处理异常。
两个 Debug 缓存的 `CAORS_WARNINGS_AS_ERRORS` 均为 ON。

| MSVC x64 配置 | 构建与 CTest | 本机日志（build/m00-evidence） |
| --- | --- | --- |
| windows-msvc-debug，共享 | 83/83 通过，含 P02 跨 DLL 子项和原有插件测试 | shared-verified-build.log、shared-verified-test.log |
| windows-msvc-static-debug，静态 | 80/80 通过 | static-verified-build.log、static-verified-test.log |

使用 `scripts/msvc.ps1` 分别执行两个 preset 的 build（Jobs 4）和 test。
随后在提交 `b33fbb52` 对应的 clang-cl 23.1.6 共享 Debug 构建上运行全套 CTest，84/84 通过，日志为 `clang-cl-full-build.log` 和 `clang-cl-full-test.log`。P01 是此后单独构建和验证的新增目标。

这组结果建立了本次修复后的 MSVC 回归基线。其他必需平台和后续 Foundation 新契约另行验收。

### Linux 常规矩阵

提交 `e021a4cd` 的[Linux 工作流](https://github.com/synchronized/caors-core/actions/runs/46426639301)
五项通过：GCC Release、Clang Release、Clang 静态 Release、Clang ASan 与 Clang UBSan。
此前 ASan 配置在覆盖检查阶段发现独立测试目标缺少插桩，修复见 `9d9553e4`。
该次运行早于 StringName、Events、矩阵 JSON 和线程池测试变更。

提交 `1e91b7bc` 的[五项 Linux 复验](https://github.com/synchronized/caors-core/actions/runs/46435410788)
全部通过，覆盖上述变更、MessagePack 尾部失败清理及 P01 退出探针。P02 的额外跨标签
统计检查与后续序列化字段访问迁移在此之后提交。

提交 `3206c7f6` 的[五项 Linux 复验](https://github.com/synchronized/caors-core/actions/runs/46445384231)
全部通过，包含 P01 双索引、JSON 字段策略的结果资源修复和数学剪切基线。

提交 `1400e3bc` 的[五项 Linux 复验](https://github.com/synchronized/caors-core/actions/runs/46452761722)
全部通过，覆盖 JSON 与 MessagePack 的 UTF-8 回归。P03 属性冻结原型位于后续提交。

提交 `50bb14a2` 的[五项 Linux 检查](https://github.com/synchronized/caors-core/actions/runs/46457716651)
全部通过，包含 P03 的逐分配点回滚和旧代并发读取。

提交 `2b3d006f` 的[五项 Linux 检查](https://github.com/synchronized/caors-core/actions/runs/46466659894)
全部通过，包含插件清单退出与持久 GUID 引用迁移。

提交 `43bf8446` 的[五项 Linux 检查](https://github.com/synchronized/caors-core/actions/runs/46469721939)
全部通过，覆盖既有多态对象字段访问。对象管理器与插件资源清理作用域的删除在此之后。

提交 `711f6226` 的[五项 Linux 检查](https://github.com/synchronized/caors-core/actions/runs/46542867555)
全部通过，覆盖对象管理器退出、插件服务撤销、排队任务的载荷析构及动态库卸载顺序。

### Windows 常规矩阵

`7273d5c9` 补充 SDT05 的旧格式 UTF-8 回归。修复前 MSVC 的序列化核心测试出现 7 个
失败断言。修复后，JSON 直接读取与 DOM 解析、MessagePack 解码、两种 writer 及
MessagePack DOM 编码均覆盖非法字节；还验证了合法码点边界、字段写入失败后重试和失败
缓冲区的资源释放。本机 MSVC 与 clang-cl 共享 Debug 全套 CTest 各 86/86 通过。
新逻辑格式、执行预算和错误路径寿命仍按 SDT05 跟踪。

`ead2661c` 的 MSVC Release 在编译 P04 测试时报告 C4702：
测试类型的复制构造始终抛出，使通用复制回调的成功返回不可达。
提交 `5f6448a4` 改为可控制失败的复制构造，先检查异常回滚，再检查同一源对象成功重试。
本机严格 MSVC Release 的 P04 通过；随后该提交的[Windows 完整矩阵](https://github.com/synchronized/caors-core/actions/runs/46432112341)
三项通过，包括 MSVC Release、Clang Release 和 Clang 静态 Release 的安装与迁移消费。
本机首次复用的旧 Release 目录曾混入已删除的 IO 目标而链接失败，本机结论取自本次创建的独立 Release 构建目录。

### Web 单线程基线

提交 `cec54f1c` 的[Web 回归](https://github.com/synchronized/caors-core/actions/runs/46544197235)
通过，覆盖注册层宿主所有权改动后的 Web 构建与该工作流的消费验证。原生 DLL 的实际卸载由原生平台单独测试。

提交 `7be743dd` 的[Emscripten 5.0.6 工作流](https://github.com/synchronized/caors-core/actions/runs/46428549827)
通过静态 Release、公共头、Node 协议、拒绝动态库与 pthread 配置、安装和迁移消费端、
浏览器跨事件循环生命周期检查。P12 还需用新 Execution、Async 和 Jobs 驱动完整链路。

## M00 基线审计出口

- 608 个文件与基线 Git 树逐路径吻合；46 份旧计划与基线计划目录吻合。4,882 条公共声明分属 113 组迁移条件，每组在逐声明审计表中有批次和验证条件。166 条暂缓声明保留原因、恢复条件及影响。
- 需求表按来源保留历史测试族、决策与原型缺口。R00–R13 是专题编号，P01–P12 的原文、实施批次与失败条件见本记录的原型表。原文仅分组列出的编号继续按组追踪。Gneiss 历史文档提及的缓冲区 clone、预算缩容尚缺明确的现行细则，M02 制定对应 API 前须对照宿主输入。
- Object/Plugin 的宿主职责、保留的底层能力与剩余调用方的替代条件已明确。八个逻辑模块继续通过一个安装目标交付，旧 include 环在 M04 处理。本机 MSVC x64 产物用 `llvm-readobj` 检查，类型及能力登记入口、系统及进程资源入口各导出一次；身份 peer DLL 与共享退出用例均导入 `caors.dll`，静态退出用例没有该依赖。
- 工具链、链接模式、依赖版本、基线失败与复验记录见上文。P01、P02、P04 有可复用原型及失败场景，其余 P0 按所阻塞的模块验收。M01 可开始接入生产 Runtime，P01/P02 的生产接口仍须独立验收。

## 尚未完成与恢复条件

`caors.core.runtime_identity_exit`、新增组合键、最近迁移的对象与 DLL 生命周期用例仅有本机编译证据，阶段运行时复验。
已记录[驻留名称查询的同机基准](../../benchmarks/results/2026-11-30-windows-msvc-string-name.md)与上文的原生身份基准，迁移后按同配置复测。
完整性能、TSan/LSan、最终安装消费和必需平台验证归 M08，真实宿主链路归 M09，均影响版本验收。
