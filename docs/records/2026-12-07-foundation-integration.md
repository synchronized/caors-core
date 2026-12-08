<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# v0.10 基础模块与逻辑值的集成验证

`feature/v0.10-foundation` 将七个实现 PR 集成到同一个可构建提交。合入顺序为 Result、虚拟地址区域与 arena、槽位句柄与池回收、缓冲冻结、系统熵、补丁校验、映射键约束。合并时保留各分支的变更记录和 Web 测试源项。[候选提交 9eb31961](https://github.com/synchronized/caors-core/commit/9eb31961)

| 使用链路 | 单项证据 |
| --- | --- |
| Result、虚拟内存与槽位句柄 | [Result 修正](https://github.com/synchronized/caors-core/pull/68)、[P11 内存区域](2026-12-06-greenfield-p11.md)、[P13 句柄与池](2026-12-06-greenfield-p13.md) |
| Core 所有权与 Identity | [P14 冻结与所有权](2026-12-07-greenfield-p14.md)、[P19 系统熵与驻留](2026-12-07-greenfield-p19.md) |
| 编辑与存档 | [P12 原生浮点、补丁与映射键](2026-12-07-greenfield-p12.md) |

## 安装包与游戏侧消费

Windows x64 的 MSVC 19.41 共享 Release 构建运行 12 组定向 CTest，全部通过。MSVC 共享 Debug 另跑值与补丁、对象存储、平台查询与 MessagePack 四组，全部通过。范围含 Result、slot_map、内存池回收、虚拟 arena、GUID 和系统查询、擦除存储与空调用、串行执行器、逻辑值、原生存档与 MessagePack。

在独立目录使用 `find_package(caors CONFIG REQUIRED)` 链接安装后的 `caors::caors`，两个消费程序通过。

- 场景程序用 UUIDv4 创建角色标识，以虚拟 arena 支持场景的 `slot_map`。一次补丁先校验生命值 10，再生成生命值 8 的新记录。MessagePack 编码后借出可写视图再冻结，验证快照地址隔离。销毁场景、重置并整理 arena 后，从快照恢复同一角色的 GUID 和生命值，新容器拒绝旧句柄。另检查系统熵可填满 513 字节，布尔键创建映射失败。
- P12 消费程序在同一个安装包上复验两种浮点宽度的双格式往返，以及标签匹配、失配、Diff 重放与旧根保留。实验源码与复现命令见上述 P12 记录。

## 同一提交的跨平台检查

Linux 在 GCC 和 Clang 的共享、静态配置及 Clang ASan、UBSan 共六组常规检查通过。Windows 的 MSVC、clang-cl 在共享和静态 Release 四种组合中均通过构建、测试和安装迁移验证。Web 单线程静态构建、Node 测试、安装消费与浏览器 smoke 通过。[Linux](https://github.com/synchronized/caors-core/actions/runs/47675893113) · [Windows](https://github.com/synchronized/caors-core/actions/runs/47675893079) · [Web](https://github.com/synchronized/caors-core/actions/runs/47675893654)

本记录覆盖当前集成批次。基础模块的接口评审见[已确认契约](../plans/greenfield-architecture.md#基础模块已确认契约)，整版发布仍依照 [v0.10.0 交付条件](../versions/v0.10.0.md)。

## 四项契约的专项复验

[实现 PR #75](https://github.com/synchronized/caors-core/pull/75) 基于上述集成版本，验证提交为 `b66b99f5ebd951a418d8ad109e5fe710055d439c`。

| 场景 | 实际观察 |
| --- | --- |
| 多态存档 | 多重继承的基类视图与完整对象地址不同。经逻辑值、JSON、MessagePack 恢复后仍为原派生类型，并保留其字段值。 |
| 名称额度 | 两线程争抢最后一项只成功一次。宿主调低上限后，DLL 可取回已有名称，新增返回 `no_buffer_space`。新名称的存档恢复和插件注册保留该错误，提高额度后重新执行成功。 |
| 系统取熵 | Linux 注入 I/O 故障、Web 在写入一个字节后抛错，UUIDv4 均传回与平台入口相同的错误。 |
| 带预算的 Diff | 验证标量、位置序列和 GUID 身份重排。耗尽时返回 `work_limit`，增大预算后可生成补丁并重放得到目标值。此验证覆盖结构计费，未测量帧耗时。 |

Windows x64 MSVC 共享 Release 运行 10 组相关 CTest，Debug 运行名称、逻辑值、DLL 边界 3 组，全部通过。另在空目录安装 Release 包，用独立的 `find_package(caors CONFIG REQUIRED)` 工程编译并运行 `game.contracts`，检查 GUID 返回类型、名称额度错误及 Diff 超限重试。

同一提交的 Linux 六组（含 ASan、UBSan）、Windows 四组及单线程 Web 全部通过。PR #75 已合入 `feature/v0.10-foundation`，合并提交 `3962342a` 的文件树与已验证提交相同。[Linux](https://github.com/synchronized/caors-core/actions/runs/47721297537) · [Windows](https://github.com/synchronized/caors-core/actions/runs/47721297565) · [Web](https://github.com/synchronized/caors-core/actions/runs/47721297622)

## 基础组件的独立安装消费

[PR #76](https://github.com/synchronized/caors-core/pull/76) 的验证提交为 `58a9cf1ca9306c1ed3383d555f84ae1fcc614dcf`。构建树和安装树都提供 Base、Platform、Memory 三个 CMake 组件，继续交付一个 CAORS 库文件。

- Windows x64 MSVC 共享 Release 在源码构建上运行三项组件测试，在独立安装工程上运行八项测试。Base 使用 `result` 并调用库导出的错误接口，Platform 查询页大小，Memory 在默认资源上构造和销毁对象。宿主先请求 Base、子工程再请求聚合入口时，两者均可编译、链接和运行。
- 另用外部 GLM 1.0.3 构建静态包。在调用端禁用 GLM 查找，三个基础组件各自通过运行测试；单独的 Base 编译探针同时检查 GLM 头和投影宏均不可见。聚合工程取得 GLM 配置；禁用 GLM 后请求聚合入口、请求未知必需组件，均在配置阶段失败。
- 使用 CMake 3.23.3 从源码构建静态生产者并安装，同版本 CMake 配置、编译和运行父工程的 Base、子工程的聚合消费者，两项测试均通过。
- 对共享安装包复用 [P00](2026-12-06-greenfield-p00.md) 的宿主与两个 DLL 取样程序。宿主和一个 DLL 链接 Memory 入口，另一个 DLL 链接聚合入口，三者的默认资源地址、驻留文本地址和共同类型编号一致。
- 本批验证组件消费和共享 Runtime。完整库的生产构建仍需 GLM；其他模块的独立导出和模块内部的源码依赖检查随对应迁移批次复验。

同一提交通过 Linux 六组配置（含 ASan、UBSan）、Windows 四组配置和单线程 Web。合入 `feature/v0.10-foundation` 的提交为 `e654c045`，文件树与通过检查的提交相同。[Linux](https://github.com/synchronized/caors-core/actions/runs/47728345987) · [Windows](https://github.com/synchronized/caors-core/actions/runs/47728345936) · [Web](https://github.com/synchronized/caors-core/actions/runs/47728346087)

## 八个组件与 Base 源码边界

[组件 PR #77](https://github.com/synchronized/caors-core/pull/77) 增加 Containers、Identity、Core、Data、Math 的构建树和安装树入口。八个组件仍共用同一份 Runtime，Data 消费程序使用当前的 `caors::core::value` 接口。

- Windows MSVC 共享 Release 通过八个组件程序。Containers 复用槽位后旧句柄失效，Identity 计算 UUIDv5，Core 从基类视图销毁完整对象，Data 重放带预算的 Diff，Math 检查默认透视矩阵近、远面的裁剪深度。含宿主的独立安装工程通过 13 项测试。
- CMake 3.23.3 使用外部 GLM 1.0.3 生产的静态包。禁用 GLM 查找时七个基础组件各自通过；请求可选 Math 和聚合入口仍可取得 Data，请求必需 Math 时配置失败。恢复 GLM 后可再次查找两个组件，独立 Math 程序通过。
- 隔离编译测试只提供断言、时钟、错误、导出宏、结果和 SHA-256 六个 Base 头。使用生产的断言、错误与摘要三个实现文件，无需链接 Runtime 即可编译、链接和运行。在临时副本的摘要实现中加入现有 Memory 头后，隔离编译按预期在该包含处失败。其余模块的物理边界尚待对应源码迁移。
- 从共享安装包构造一棵 65 层记录树，根深度为 1。构造成功；默认 JSON 和 MessagePack 编码均拒绝，将各自 `max_depth` 设为 65 后均可编码。调用方可依赖的预算规则见[基础模块已确认契约](../plans/greenfield-architecture.md#基础模块已确认契约)。

[数学 PR #78](https://github.com/synchronized/caors-core/pull/78) 补充向量和四元数的 `try_normalize`。专项用例覆盖零输入、NaN、无穷、有限极值和四元数分量顺序。本机 Windows MSVC 共享 Release 的 102 项 CTest 全部通过，包含基础数学和八个组件消费程序。

首轮 Linux ASan 覆盖检查发现独立编译的 Base 原语没有启用消毒器。修正测试目标后，组件和数学的同一提交 `299841e6` 通过 Linux 六组（含 ASan、UBSan）、Windows 四组以及单线程 Web 验证。两批改动合入 `feature/v0.10-foundation` 后的提交为 `05d22537`，文件树与验证提交相同。[Linux](https://github.com/synchronized/caors-core/actions/runs/47732349509) · [Windows](https://github.com/synchronized/caors-core/actions/runs/47732349510) · [Web](https://github.com/synchronized/caors-core/actions/runs/47732349714)

## 值树深度与小栈读取

- Windows MSVC x64 与单线程 Emscripten 的专项用例均以根为第 1 层。64 层记录树用默认预算可往返；65 层用默认值返回 `recursion_limit`，提高到 65 后可读写。256 层在预算 255 时被拒绝，将参数设为 257 返回 `invalid_argument`。JSON 和 MessagePack 的读、写入口分别检查。
- 在 Web 默认 64 KiB 栈启用栈检查，原有两个自描述读取器读取 256 层记录树时均耗尽栈。改为堆上保存待完成的复合节点后，记录树及混合记录、身份序列、映射和标签的 256 层样本均可往返。混合树重编码核对整份文档，覆盖路径以外的字段和映射项。
- 对 256 层记录树用 Path 读取叶子，应用 Patch 后从旧根和新根读到各自的值，再用逆补丁恢复。全部所有者离开作用域后，Base 记录的存活字节回到基线。这些数据覆盖本节的树形和操作，更深的内存树未做验收。[回归用例](../../tests/serialization/value_depth/record_depth_test.cpp)

## 受检透视相机

- Windows x64 MSVC 19.41 静态 Release 的 `caors.math.basic` 和 `caors.component.math` 通过。左右手系分别组合两种裁剪深度，核对有限远面的近远边界，以及无限远相机在近面和远处有限点的投影。失败路径覆盖无效视场角、宽高比、近远面及无法表示的矩阵系数。[投影测试](../../tests/math/basic/checked_projection_test.cpp)
- 从该安装前缀单独请求 Math，消费端编译、链接并运行通过。单线程 Emscripten Release 的 `caors.web.protocol` 也运行了同一组投影测试。[安装消费用例](../../tests/installed_package/math_component/math.cpp)

## Events 全量派发与关闭

Windows MSVC 静态 Debug 和 Release 的 `caors.events.dispatcher` 验证了两种队列创建顺序。回调新投递的同类、异类和首次出现的类型都在下次更新派发，显式嵌套更新独立取批。满载与关闭均保留传入的独占载荷；清空批次时，正在执行的回调仍能访问其载荷。监听异常后可重试剩余事件。逐个分配点注入失败，首次入队与固定批次均能恢复并重新派发。[派发器测试](../../tests/events/dispatcher/dispatcher_test.cpp)

## Events 跨模块队列

Windows x64 MSVC 共享 Release 运行 `caors.events.shared_dispatcher`。宿主与两个分别编译的 DLL 绑定同一公共事件；插件投递一次，宿主和两个插件的监听者各收到一次。分别派发插件私有队列时，同名私有事件互不影响。插件在绑定前已自行创建队列时得到冲突错误，已入队载荷仍留在原队列。

测试卸载第一个 DLL，用模块静态对象的析构计数确认卸载已执行，宿主仍处理第二个插件的事件。重新加载第一个 DLL 并绑定后，只有新监听者和仍存活的监听者收到下一次投递。两个插件全部卸载后，宿主继续使用并最终销毁自己的队列。[宿主测试](../../tests/events/shared_dispatcher/host.cpp)

Windows 静态 Debug 的 `caors.events.dispatcher` 和单线程 Emscripten 的 `caors.web.protocol` 验证重复声明、绑定到错误派发器和容量拒绝。Web 只覆盖单模块路径。

## Diagnostics 日志和 Memory 裸存储

提交 `6bcad61a` 的 Windows x64 MSVC 静态 Debug 和共享 Release 均通过 `caors.diagnostics.logger` 和 `caors.memory.memory_block`。禁用和过滤路径未调用格式化函数，Base 默认分配标签的计数保持不变。向预分配缓冲写入和派发后，指定跟踪资源的分配次数保持不变。三个并发生产者共尝试 300 次写入，交付数加丢弃数为 300。在消费回调中等候另一线程完成投递，随后第二轮收到新记录。异常接收端、同线程间接重入及超长记录分别覆盖。同一共享 Release 构建将日志测试重复运行 100 次，全部通过。[日志测试](../../tests/diagnostics/logger/logger_test.cpp)

裸块移交后，使用返回描述中的原资源、字节数和对齐手动释放，包含一次成功的零字节分配。静态 Debug 复验 `caors.core.value`，共享 Release 复验 `caors.memory.pmr_boundary`。在两个全新安装前缀中均只安装新的 Memory 头；关闭 GLM 查找的外部消费工程分别链接 Memory 和 Diagnostics，通过 `caors.component.memory` 与 `caors.component.diagnostics`。单线程 Web 的 `caors.web.protocol` 通过日志过滤、容量、重入与可用的异常用例。[裸块测试](../../tests/memory/memory_block/block_test.cpp)

## Data 公共入口与实现目录

提交 `416b407d` 将六个 Data 公共头迁到 `include/caors/data/`，五个实现文件及内部键排序头迁到 `src/caors/data/`。Clang 用 `-MM` 检查六个公共头和五个实现的传递包含，结果均无 Meta 和 Serialization 头。该检查覆盖源码包含关系，组件仍链接同一份 Runtime。

Windows x64 MSVC 静态 Debug 的 `caors.data.value`、`caors.core.byte_buffer` 和 `caors.component.data` 通过。全新安装前缀中有六个新头，旧的 `core/value/` 和 `core/identified_sequence.h` 均未安装。禁用 GLM 查找的外部 [Data 消费程序](../../tests/installed_package/components/data.cpp) 通过新命名空间构造稳定身份序列、计算 Diff 并重放补丁。单线程 Web 的 `caors.web.protocol` 通过，对应值树、路径与补丁用例已切换到新入口。

## Memory 作用域 Arena 与字节预算

提交 `acd7366f` 的 Windows MSVC x64 静态 Debug、共享 Release 均通过 `caors.memory.arena`、`caors.memory.budget`、`caors.component.memory`。覆盖嵌套回滚、线程局部资源、预算溢出边界与跨线程归还。静态 Debug 另通过 `caors.meta.method`、`caors.serialization.api`、`caors.serialization.core`、`caors.serialization.messagepack`。Clang 对两个新公共头及其实现生成传递包含清单，均未引入 Core。

两个 Windows 构建和单线程 Emscripten Release 均安装至全新前缀。外部工程禁用 GLM 查找后链接 `caors::memory`，通过新公共头验证 Arena 回滚和预算归还；三个前缀均只安装新的 Arena 和预算入口。Emscripten 另通过 `caors.web.protocol`。Linux 与跨平台矩阵留待本轮迁移整合后运行。[安装消费用例](../../tests/installed_package/components/memory.cpp)

## 默认堆、PMR 与基础容器

提交 `8a7b29e0` 将默认资源、分配器、普通堆和标签迁至 Memory，将标准容器别名和 small_vector 迁至 Containers。Clang 的 `-MM` 传递包含检查覆盖 16 个 Memory 公共头，未引入 Containers、Core、Meta、Identity 或 Diagnostics。

Windows MSVC x64 静态 Debug 通过普通堆、分配器、容器、Memory 和 Containers 组件、Meta 顺序容器、类型、值与序列化值测试。共享 Release 通过宿主和 DLL 的 PMR 边界测试。Windows 静态、共享与 Emscripten Release 分别安装到全新前缀；禁用 GLM 查找后，两个外部消费程序分别验证标签用量归零与关联容器向字符串传递指定资源。Windows 静态聚合包消费和 Web 协议测试也通过。[Memory 消费用例](../../tests/installed_package/components/memory.cpp) [Containers 消费用例](../../tests/installed_package/components/containers.cpp)

首轮 Linux 构建发现四个序列化测试文件仍使用旧的字符串类型简写，已改用 Containers 的字符串类型。[首轮 Linux 构建](https://github.com/synchronized/caors-core/actions/runs/47777162942)

## Identity 运行时类型编号

Windows x64 MSVC 共享 Release 通过 `caors.identity.type_id`、`caors.core.native_identity_boundary` 和 `caors.component.identity`。跨库测试覆盖宿主与两个 DLL 并发查询共同类型、模板实参限定符和编号表分配失败回滚。MSBuild 的跨库测试目标因路径长度限制改用较短的中间目录构建。

Clang 分别独立编译两个 Identity 公共头，传递包含清单中均无 Core、Meta、Memory 或 Containers。全新安装前缀只提供新的编号与编译器名称头；外部工程仅链接 `caors::identity`，验证根命名空间和模块入口返回相同编号，以及 void 的无效值。[安装消费用例](../../tests/installed_package/components/identity.cpp)

## Identity 的 GUID、声明身份和驻留名称

Windows x64 MSVC 共享 Release 通过 GUID、驻留名称、Identity 组件、Meta 类型、跨 DLL 的 PMR 边界以及两种加载顺序的 Meta 插件身份回归，共七项。Clang 单独编译四个新公共头，传递依赖均未引入 Core、Meta 或 Serialization；两个声明 traits 头也未引入运行时驻留或发号接口。

新前缀安装后，外部工程仅链接 `caors::identity`，通过业务类型特化读取声明名称与 GUID，并以同一名称驻留和查询。原 Base 与 Core 下的四个旧头均未安装。[安装消费用例](../../tests/installed_package/components/identity.cpp)

Linux 取熵失败测试已更新 GUID 实现路径。本机未启用 WSL，Linux 专项留至平台集成验收。插件私有类型的模块隔离仍依据 P03 原型单独接入；上述测试验证本批公共入口和既有行为。

### Identity 公共头平铺复验

Clang 以 C++20 分别编译 `include/caors/identity/` 顶层的六个头。Windows x64 MSVC 共享 Release 的 `caors.component.identity` 在源码构建和全新安装前缀的外部工程中均通过。已核对安装目录只含这六个头；编号表和驻留池继续从私有实现目录编译。

### Memory 的 Arena 与预算公共头平铺复验

Clang 以 C++20 分别编译 `caors/memory/arena_resource.h` 和 `caors/memory/memory_budget.h`。Windows x64 MSVC 共享 Release 通过 `caors.memory.arena`、`caors.memory.budget` 和 `caors.component.memory`。在全新安装前缀中，两个头均位于 Memory 顶层，原单头子目录均未安装；外部工程链接 `caors::memory` 后通过 Arena 作用域回滚与预算归还检查。[安装消费用例](../../tests/installed_package/components/memory.cpp)

### Memory 全部公共头与实现平铺复验

Clang 以 C++20 分别编译 Memory 顶层的 16 个公共头。Windows x64 MSVC 共享 Release 通过 15 项 Memory 和组件测试，覆盖分配失败、跨 DLL 释放以及 Containers 消费。全新安装前缀中 Memory 头清单与源码一致，均直接位于 `include/caors/memory/`。外部工程分别链接 `caors::memory` 和 `caors::containers`，两项测试均通过。[Memory 消费用例](../../tests/installed_package/components/memory.cpp)

### P03 接入正式 Meta 注册表

正式注册、校验、批量提交与失败回滚已移除 RTTI 辅助索引。Windows x64 MSVC 共享 Release 的 Meta 类型、注册表、构建器、能力、批量注册、类型注册及两种 DLL 加载顺序共八项测试通过。类型注册测试在编译期检查查询接受 CAORS 编号并拒绝 `std::type_info`，在分配失败后复查编号、名称和 GUID 索引。[注册测试](../../tests/registration/type_builder/type_builder_test.cpp)

两个 DLL 的回归覆盖现有共享类型的重复登记与跨注册代能力绑定。正式 Identity 仍按编译器名称分配原生编号，同名私有类型的隔离和重载后分配新编号留到模块加载域接入时复验。[P03 原型证据](2026-12-06-greenfield-p03.md)

### 插件私有类型身份

正式 Identity 将普通原生类型的槽位保存在实例化它的二进制映像中，Runtime 统一分配不重复的编号。Runtime 的名称表只用于底座明确提供的类型。槽位只保存编号和绑定状态，Runtime 不保存插件地址。共同业务类型按[插件接入指南](../guides/plugin-integration.md#共享原生类型)在首次查询前绑定。

Windows x64 MSVC 共享 Release 通过 18 项 Identity、Meta、注册、数学和序列化专项测试。两个 DLL 从同一文件编译各自的私有类型，以不同注册名同时进入同一注册表。两种加载顺序均通过。仅卸载再加载 A 时，A 的私有编号更新，B 的私有编号保持原值，A 重新绑定后仍能访问宿主的共享类型。两侧还核对了规范标量、普通字符、字节、重复绑定及补绑冲突。并发首次查询与绑定竞争、两种动态库加载顺序三项各连续通过八次。[双插件用例](../../tests/meta/plugin_identity/plugin_identity_test.cpp) [并发与分配失败用例](../../tests/core/native_identity_boundary/host.cpp)

属性按登记方的原生类型执行转换，路径复制借用文本时由具体描述符读取视图，数学记录使用调用模块的原生编号。回归覆盖属性文本解析、临时键寿命、数学记录往返及跨库构造、能力与析构。[路径键测试](../../tests/meta/value/value_path_test.cpp) [数学记录测试](../../tests/serialization/math/math_record_test.cpp)

Clang 按项目配置独立编译 14 个受影响的公共头。外部工程从全新安装前缀仅链接 `caors::identity`，验证签发、重复绑定与查询。本机 Emscripten 静态 Release 的 `caors.web.protocol` 通过。当前机器未启用 WSL，正式实现的 Linux ELF 卸载与符号可见性留到本批平台集成时在 Linux 上复验，完成前仍计入版本验收待办。[外部消费](../../tests/installed_package/components/identity.cpp)

### Events 同步订阅与安装消费

Windows x64 MSVC 19.41 共享 Release 下，`caors.events.signal`、`caors.events.dispatcher`、`caors.events.shared_dispatcher`、`caors.core.delegate` 和 `caors.component.events` 五项 CTest 通过。用例覆盖按连接顺序广播、回调内断开与嵌套广播、作用域析构断开，以及宿主和两个插件共用事件队列。[同步订阅用例](../../tests/events/signal/signal_test.cpp) [跨插件用例](../../tests/events/shared_dispatcher/host.cpp)

Clang 以 C++20 从全新安装前缀分别编译 Events 的四个公共头，并核对 Core 下三个旧订阅头均已移除。外部工程禁用 GLM 查找，只请求并链接 `caors::events`，验证事件入队、派发及监听离开作用域后停止接收。[消费用例](../../tests/installed_package/components/events.cpp)

### Execution 关闭与续体排空

从 [P05 续体原型](2026-12-06-greenfield-p05.md)接入按需增长与固定容量两种策略，适配正式 Memory 公共头。Windows x64 MSVC 19.41 共享 Release 构建手动执行器、串行执行器、线程池、定时服务、Async 运行时和 Jobs 调度器。对这六组 CTest 使用 `--repeat until-fail:10`，每组连续通过十次。

手动执行器和单 worker 池在普通队列已满时关闭，拒绝新预约并将新任务留在调用方。关闭前已接纳的普通任务执行完毕，外部生产者在关闭后发布结果，原等待者回到指定执行器一次并释放协程帧。四个生产线程并发取得的 160 张线程池许可在关闭后全部兑现。串行执行器在本地或底层扩容失败后都能重试，已取得的许可在两层关闭后兑现，期间没有新增队列分配。Jobs 在图提交途中预约失败会归还此前取得的席位，整图可重试。[协程用例](../../tests/async/runtime/continuation_drain_test.cpp) [串行执行器用例](../../tests/execution/serial_executor/serial_executor_test.cpp)

单线程 Emscripten 静态 Release 的 `caors.web.protocol` 通过，覆盖只有一个普通席位时先挂起 100 个等待者，再关闭、发布结果和轮询，最终每个等待者恢复一次且执行器停止。全新 Windows 共享安装包的 `caors.installed_execution_consumer` 也通过，覆盖同时排空普通任务和关闭后兑现的续体。Linux 并发与 sanitizer 留到运行模块合并前在集成批次复验，仍属版本验收待办。[安装消费](../../tests/installed_package/consumer/execution.cpp)

### Async 场景卸载与共享等待

在正式运行时复用 [P05 场景原型](2026-12-06-greenfield-p05.md#场景卸载与共享加载)的两种交付顺序。场景 A 先撤回等待时，游戏执行器驱动 A 退出并释放脚本持有的场景引用，资源管理器和场景 B 继续等待；销毁 A 后发布结果，B 取得 42。若生产者先发布，两个场景都取得 42。另在单 worker 池中控制脚本的取消检查点，确认请求取消后作用域一直等到脚本实际退出。[场景用例](../../tests/async/runtime/runtime_test.cpp)

Windows x64 MSVC 19.41 共享 Release 运行 `caors_async_runtime_test "[scene],[interleaving]"` 三项通过。交错用例按三个固定种子共运行 96 轮，覆盖 3,072 个等待者，在发布结果、场景取消、关闭接纳与宿主轮询之间检查每个等待者退出一次、释放帧内引用以及最终排空。`caors.async.runtime` 整组 CTest 连续十次通过。单线程 Emscripten 静态 Release 的 `[scene]` 用例覆盖两种交付顺序，59 个断言通过，`caors.web.protocol` 也通过。Linux 并发与 sanitizer 随运行模块合并前的集成批次复验。[并发用例](../../tests/async/runtime/continuation_drain_test.cpp)

### Async 协程帧的内存资源

在正式 Async 中接入 [P05 帧分配原型](2026-12-06-greenfield-p05.md#协程帧的资源与失败时机)，通过 Memory 的公共接口访问默认或显式 PMR。Windows x64 MSVC 19.41 共享 Release 的 `caors_async_runtime_test "[frame]"` 五项用例、56 个断言通过。`caors.async.runtime`、含跨 DLL 子协程的 `caors.async.frame` 和 `caors.jobs.scheduler` 三组 CTest 各连续通过十次。

未提交任务释放后，默认资源的存活字节回到基线；显式资源分配的帧在正常恢复或取消后均已归还，释放时使用原来的指针、大小和对齐。创建帧时注入 OOM，调用点收到 `std::bad_alloc`，关闭执行器后直接进入停止状态。取得帧内存后注入实参移动异常，分配的块也归还原资源。成员协程持有 64 字节对齐的结果，工作线程释放了在调用线程申请的帧。对齐用例覆盖 promise 内的结果；跨挂起点的过对齐局部对象按[使用约定](../reference/tasks.md#协程帧的内存资源)处理。[用例](../../tests/async/runtime/frame_resource_test.cpp)

单线程 Emscripten 静态 Release 的帧资源用例通过四项、47 个断言，`caors.web.protocol` 和 `caors.async.frame` 通过。全新 Windows 安装包的外部协程程序向任务传入自己的 PMR，`caors.installed_coroutine_consumer` 通过。Clang 以 `-fno-exceptions` 对帧实现和已有 Async 无异常探针通过语法检查。Linux 共享库及 sanitizer 运行结果仍待运行模块合并前的集成批次核实。[安装消费](../../tests/installed_package/consumer/coroutine.cpp)

### Jobs 节点失败与关闭排空

在 `0d3f5d48` 的调度器上新增分支图用例后，失败节点使独立分支的两个回调均未执行，宿主协助执行时也过早收到了完成通知。修正后分别交换两个根节点的次序，由自动调度单独驱动或先经宿主 `pump(1)` 协助。调度器和执行器均已关闭时，独立分支仍执行两个回调，失败分支的直接、间接与多前驱后继均跳过，完成回调只收到一次 `failed`，最终排空。双 worker 用例在两个节点同时进入回调后关闭接纳，分别检查继续运行和整图取消；在途节点退出后才发布终态，已报告的失败优先。[调度器用例](../../tests/jobs/scheduler/scheduler_test.cpp)

Windows x64 MSVC 19.41 共享 Release 运行 `caors_jobs_scheduler_test "[jobs.failure]"`，两项用例的 100 个断言通过；`caors.jobs.scheduler` 整组 CTest 连续通过 25 次。单线程 Emscripten 静态 Release 的分支图用例通过 78 个断言，`caors.web.protocol` 通过。Linux 并发及 sanitizer 留到运行模块合并前的集成批次复验。

### Jobs 节点临时内存与归约

在 `6f0520e1` 上验证节点在正常返回、报告失败和请求取消三种情况下均归还临时空间。同一线程嵌套轮询另一张图时，外层节点的对象仍然有效；后续节点可以复用回滚后的地址。两个并行 worker 同时借用时取得不同资源。固定分块归约验证了空输入发布初值、尾块不足时按块序合并，以及部分块算完后取消时保留原输出。[调度器用例](../../tests/jobs/scheduler/scheduler_test.cpp)

Windows x64 MSVC 19.41 共享 Release 的专项用例通过 133 个断言，`caors.jobs.scheduler` 整组连续通过 25 次。单线程 Emscripten 静态 Release 的专项用例通过 125 个断言，`caors.web.protocol` 通过。外部程序从全新 Windows 安装包链接 `caors::caors`，在节点中使用 PMR 容器，核对计算结果并排空调度器。1、2、4 个 worker 的吞吐及尾延迟见[同机测量](../../benchmarks/results/2026-12-07-jobs-scratch.md)。Linux 并发与 sanitizer 随运行模块合并前的集成批次复验。

### 数学反射与存档恢复

从独立安装目录配置两个 Windows x64 MSVC 19.41 共享 Release 工程。只请求 `math` 的工程完成投影计算；只请求 `math_meta` 的工程冻结注册表后，通过反射把 `vec3.x` 从 1 改为 4，并找到 `transform` 的平移、旋转和缩放字段。两个工程均未导入聚合目标。单线程 Emscripten 静态 Release 安装包也通过相同的编辑器用例。[Math 消费](../../tests/installed_package/math_component/math.cpp) [编辑器消费](../../tests/installed_package/math_meta_component/editor.cpp)

Windows 的数学反射用例通过 89 个断言，覆盖注册代隔离、分量和几何字段、矩阵列以及可选的双精度和整数类型。数学序列化用例通过 155 个断言。恢复变换时只登记一次存档记录，分别从 JSON 和 MessagePack 恢复原生 `transform` 后，用同一注册代读取并改写其平移字段。既有的标量精度和固定 GUID 往返用例一并复验。数学基准已改用冻结代构造反射调用的实参，`caors_benchmarks 2` 完整运行通过，仅用于验证调用路径。Linux 安装消费与整版矩阵留到集成验收。[数学反射](../../tests/math/meta/registration_test.cpp) [存档用例](../../tests/serialization/math/math_record_test.cpp)

### 游戏独立消费数学存档适配

Windows x64 MSVC 19.41 共享 Release 和单线程 Emscripten 静态 Release 分别安装到新目录。独立游戏工程仅请求并链接 `math_serialization`，一次注册后分别写出 JSON 和 MessagePack，读到两个新的 `transform`，核对平移、旋转和缩放，再用该注册代修改平移。两套安装包均通过 `caors.component.math_serialization`。Windows 仓内的数学序列化测试也通过。[游戏消费程序](../../tests/installed_package/math_serialization_component/save_game.cpp)

### 离线存档格式与 Schema

独立检查器请求 `serialization_format` 和 `serialization_schema`，关闭消费端的 GLM 查找。它使用源契约把普通 JSON 读成逻辑记录，把必需字段 `points` 迁移为 `score`，校验新契约和整数值 73，再按新契约写出 MessagePack 并读回同一个逻辑值。Windows x64 MSVC 19.41 共享 Release 和单线程 Emscripten 静态 Release 安装包的 `caors.component.save_inspector` 均通过。另从 Web 安装包复制一份省去 Meta、Registration、Math、Integration 和 GLM 头的测试前缀，从头编译并运行同一检查器通过。两种组件仍链接同一份 CAORS Runtime，验证范围是消费侧的编译与使用边界。Windows 仓内的 `caors.serialization.value` 也通过。[检查器源码](../../tests/installed_package/save_inspector/inspect.cpp)

### 自定义玩家存档与关卡配置交叉读写

独立工程只请求并链接 `serialization_native`，为玩家的等级和分数登记字段，一次冻结后通过 JSON 和 MessagePack 分别保存、恢复。输入先给出新等级、再给出类型错误的分数时，预检失败，玩家的两个字段均保留原值。Windows x64 MSVC 19.41 共享 Release、新前缀的单线程 Emscripten 静态 Release 均通过。Web 还使用省去 Math、Integration、数学记录和 GLM 头的安装包副本重新编译并运行通过；两种平台仍使用各自的完整 Runtime。[安装消费用例](../../tests/installed_package/components/serialization_native.cpp)

关卡用例包含嵌套记录、列表、空的可选字段、持久字段别名和最大的 64 位无符号整数。原生计划写出的 JSON 与 MessagePack 经导出的 Schema 解码后，与直接采集的逻辑值相等；从该逻辑值编码的数据也能恢复到新的原生对象，重新采集结果相等。Windows 的 `[plan-io]` 六个用例、338 个断言通过，`caors.serialization.api`、`caors.serialization.value` 及原生和数学存档两个组件测试通过。本批覆盖上述数据形状的 V-S05 比对；自定义 Codec 的策略与原生恢复失败边界仍由 V-S04 跟踪，Linux 安装消费留到集成验收。[交叉读写用例](../../tests/serialization/value/plan_io_test.cpp)

### 基础模块 include 与配置归属

Windows x64 MSVC 共享 Release 的 7 项相关 CTest 通过，覆盖依赖检查、检查器反例、Base 独立编译、聚合配置、Containers 与 Platform。单线程 Emscripten 静态 Release 的 4 项相关 CTest 通过，覆盖两项依赖检查、Base 独立编译与 Web 协议。Emscripten 另在关闭异常和显式设置 `CAORS_FORCE_DISABLE_EXCEPTIONS` 两种配置下验证了 Base 的异常标志。[依赖规则与本地命令](../guides/development.md#基础模块的-include-依赖)

### 类型声明与 Meta 参数转换失败

Windows x64 MSVC 共享 Release 与单线程 Emscripten 静态 Release 均从隔离的五个 Identity/Base 头编译、链接并运行了游戏类型声明用例，程序只需标准库即可读取名称和 GUID。两套全新安装包的独立 Identity 消费程序也验证了 `caors.string` 内建名称与未声明名称的空值。[隔离用例](../../tests/identity/declaration/player.cpp) · [安装消费](../../tests/installed_package/components/identity.cpp)

Windows 的 Meta Builder、Method 与 Web 协议测试通过。耗尽匹配用的临时资源时，位置和具名参数路径都传播 `std::bad_alloc`，换回可用资源后仍可匹配。Web 的独立分配失败用例在解析合法长浮点文本时拒绝分配，调用方捕获原异常且输出保持原值。[方法匹配](../../tests/meta/builder/builder_test.cpp) · [Web 浮点后备路径](../../tests/web/float_allocation_test.cpp)

### 完整玩家存档替换与 Codec 版本选择

以 `51677014` 的 Windows x64 MSVC 共享 Release 和单线程 Emscripten 静态 Release 安装包编译独立工程。玩家初始等级 2、分数 60。两种格式均解出符合 Schema 的等级 9、分数 -1，原生 setter 拒绝负分。`plan.replace` 返回替换阶段的字段路径 `score`，两个原值均保留；同一输入走 `restore_into` 时返回原地恢复阶段的相同路径，等级已变为 9、分数仍为 60。随后在同一目标上重试有效存档，完整安装等级 4、分数 730。两端的 `caors.component.serialization_native` 均通过。最终安装使用不会抛出的原生赋值；其他业务 setter 的失败保证由宿主定义。[安装消费](../../tests/installed_package/components/serialization_native.cpp)

Windows 本地 `caors.serialization.api` 和 `caors.serialization.codec` 通过。同一记录 GUID 导出版本 1 和 2；两代 Codec 的数值偏移分别为 100 和 200。第 2 代写出的同一段 MessagePack，在第 2 代读作 42，在第 1 代读作 142。直接传入另一代的原生借用则返回 `invalid_type` 并保留目标。[版本选择](../../tests/serialization/codec/custom_codec_test.cpp)

### 插件卸载时排空在途读档

Windows x64 MSVC 19.41 共享 Release 中，宿主加载真实 DLL，由插件登记私有玩家类型、分数字段和带析构探针的注册元数据。临时注册构建器和宿主的计划集持有者退出后，只剩线程池任务持有旧计划集。用信号量把读档停在插件 setter 内，宿主关闭线程池并确认新投递得到 `submit_error::closed`。放行后依次观察到 setter 完成、接收存档的玩家析构、旧注册代元数据析构，宿主 join 返回后才关闭动态库。DLL 静态对象的析构回调确认映像实际卸载。

`caors.serialization.plugin_lifetime` 连续通过 25 次，每次分别加载插件测试分数 42 和 -1。正数成功写入，负数返回 `invalid_field` 和路径 `score`，两次卸载顺序相同。线程池、Meta 模块寿命、Platform 回调寿命、序列化 API、Codec 与本用例共 6 项 CTest 通过。Linux ELF 的真实卸载仍待平台集成时复验，本机未启用 WSL；单线程 Web 不支持动态库，此项不适用。[宿主](../../tests/serialization/plugin_lifetime/host.cpp) · [插件](../../tests/serialization/plugin_lifetime/plugin.cpp)

### 内存分配观测与日志接入

正式的 `debug_tracking_resource` 接入 P01 的静止期观察器。回调中遍历源资源的存活表，并在源资源和另一资源各申请、归还内存。收到两个外层事件，两个资源各省略四个嵌套通知，实际块全部归还。无效对齐和注销后的操作均未发出通知。Windows x64 MSVC 共享 Release 的并发用例让两个线程同时进入同一观察器，均完成嵌套分配；整组 `caors.memory.debug_tracking` 连续通过 25 次。单线程 Emscripten 静态 Release 的 Web 协议用例覆盖同线程跨资源重入。[观察器测试](../../tests/memory/debug_tracking/observer_test.cpp)

两端分别从新安装目录构建独立消费程序，仅链接 `caors::memory_diagnostics`。验证 debug 级别过滤、一对分配与释放记录的大小和对齐、缓冲已满后丢弃两条、注销后停止通知，以及写入时预分配缓冲的资源分配次数保持不变。Windows 的既有日志测试以及两端的基础模块依赖检查均通过。[消费程序](../../tests/installed_package/components/memory_diagnostics.cpp)

### 执行器任务与作用域计时

在手动执行器上驱动串行执行器，关闭两者后兑现已预约的续体。游戏作用域、串行任务和底层工作项依次交付三个完整区间，时间逐层包含，线程一致。关闭后拒绝的新工作和未安装观察器时的工作均没有记录。接收端回调可查询执行器状态，同线程递归写入会被计数并丢弃。启用异常时，游戏栈展开仍结束区间，接收端抛出后可继续接收。[追踪用例](../../tests/diagnostics/trace/trace_test.cpp)

Windows x64 MSVC 共享 Release 下，单 worker 用例核对实际执行线程，双 worker 用例验证同时进入同一接收端；追踪测试连续通过 25 次。既有日志测试和三种执行器的回归测试通过。单线程 Emscripten 静态 Release 的 Web 协议测试覆盖手动和串行路径。两端均通过 include 依赖检查，并从各自新安装的包仅链接 `caors::execution_diagnostics`，收到游戏作用域和外层工作项各一条记录。本批未测 Linux 原生线程池，留到原生平台集成验证。[安装消费](../../tests/installed_package/components/execution_diagnostics.cpp)

### 诊断计数与手动队列追踪开销

Windows x64 MSVC 19.41 共享 Release 与单线程 Emscripten 静态 Release 均验证了计数器精确达到 64 位上限、加零、跨过上限及饱和后继续累加。Windows 还运行了两个线程对同一计数器累加的用例。两端均从本批新安装目录构建并运行了只链接 `caors::diagnostics` 的消费程序。[边界用例](../../tests/diagnostics/counter/counter_test.cpp) · [安装消费](../../tests/installed_package/components/diagnostics.cpp)

同机运行 Windows 共享 Release 的 `caors_scheduler_benchmarks` 五次。每轮在同一条已构造的手动队列上先关闭再开启追踪，每组测 10,000 次提交与轮询。观察器收到每个已执行工作项的区间，接收端仅自增记录数。两组的工作项 PMR 探针均为零分配，队列资源也没有新增分配。关闭时吞吐为每秒 672 万至 702 万次，开启时为 525 万至 550 万次。工作项只写一个布尔值；实际游戏中的接收端处理、跨线程争用与每帧耗时需按游戏负载另测。[基准源码](../../benchmarks/execution/scheduler_bench.cpp)

### 跨执行器事件订阅

用容量为一的手动执行器接收跨执行器订阅。首次发布被接纳，第二次满载时把工作项交还发布线程。修改原始字符串、断开订阅并销毁事件源后，先轮询，再重投第二项，按序收到原始的两份载荷。只移动接收函数持有的对象在最后一项执行后释放。另覆盖已关闭执行器归还工作项，以及事件复制抛出后仍可继续发布。[边界用例](../../tests/integration/events_execution/events_execution_test.cpp)

Windows x64 MSVC 共享 Release 上，由工作线程发布，主线程在 join 后断开连接，再轮询并核对实际接收线程。Windows 和单线程 Emscripten 静态 Release 均通过基础依赖检查。另从两份新安装包只请求 `events_execution`、关闭 GLM 查找并运行独立消费程序，验证队列拒绝后只向目标订阅补送。[安装消费](../../tests/installed_package/components/events_execution.cpp)

### 协程单次等待事件

Windows x64 MSVC 共享 Release 的事件等待专项连续通过 25 次。启动前发布、重复发布和复制载荷期间的嵌套发布均不会额外交付。工作线程请求取消、事件先完成或等待先撤回、取消与复制异常相遇、清除订阅、销毁事件源、运行时额度或续体席位不足，都只产生一个终态，手动执行器排空后无残留订阅和活动操作。启用异常的单线程 Emscripten 静态 Release 在 Web 协议测试中覆盖对应的单线程路径。[专项用例](../../tests/integration/events_async/events_async_test.cpp)

从两端新安装的包分别仅请求 `events_async` 并关闭 GLM 查找。等待挂起后关闭执行器，连续发布 42 和 7，在已预约的续体上取回 42，两端的消费程序均通过。Emscripten 另以 `-fno-exceptions -fsyntax-only` 编译此消费程序；此项只覆盖禁用异常的编译兼容性。[消费程序](../../tests/installed_package/components/events_async.cpp)

### 存活分配快照与重试

用可在输出分配时向源表新增记录的 PMR 资源复验计数与复制之间的容量变化。一次增长后重试得到完整结果；连续增长耗尽三次填充尝试时返回失败，原视图及标签仍有效。注入输出分配异常后也能读取原快照，并可在资源恢复后再次刷新。另验证源码位置文本是独立副本、空标签和空字符串可区分、固定缓冲不足时保持原样，以及旧数组接口在源锁外扩容。[专项用例](../../tests/integration/memory_containers/memory_containers_test.cpp)

Windows x64 MSVC 共享 Release 的专项连续通过 25 次，包含另一线程持续分配和归还带临时标签的内存。单线程 Emscripten 静态 Release 的 Web 协议测试通过。两端均通过基础模块依赖检查，并从新安装的包仅请求 `memory_containers`，运行内存示例和独立消费程序。销毁源资源并覆盖原标签后，消费程序仍读到原记录；销毁快照后输出资源的占用归零。[安装消费](../../tests/installed_package/components/memory_containers.cpp)

### 独立请求作业调度与协程等待

从 Windows x64 MSVC 共享 Release 和单线程 Emscripten 静态 Release 各自的新安装目录分别配置两个独立工程。每次只请求并链接 `jobs` 或 `async_jobs`，同时关闭 GLM 查找。纯 Jobs 消费程序提交四项分块计算，关闭队列后排空，每项执行一次。协程消费程序启动两个作业观察者，撤回其中一个，作业仍在工作队列执行一次，另一位观察者在游戏队列取得成功终态，最后运行时和调度器均排空。[作业调度](../../tests/installed_package/components/jobs.cpp) · [协程等待](../../tests/installed_package/components/async_jobs.cpp)

Windows 的调度器回归及 Web 协议测试通过。Web 独立工程首次遗漏异常配置，取消用例在抛异常时中止；按 Web 指南设置编译选项 `-fexceptions` 和链接选项 `-sDISABLE_EXCEPTION_CATCHING=0` 后，两个独立工程均通过。[Web 安装消费](../guides/emscripten.md)

### 数学身份与场景宿主验证

从上一版注册表逐项核对 37 组原生类型、名称及 GUID，三者均与新声明一致。Windows x64 MSVC 共享 Release 和单线程 Emscripten 静态 Release 的新安装包分别在独立工程中只请求 math_identity、math_meta 或 math_serialization，编译运行身份查询、反射编辑及数学存档读写。身份查询在另一翻译单元使用 GLM 原生别名；Windows 使用独立 DLL，Web 使用静态库。[身份消费](../../tests/installed_package/math_identity_component/game.cpp)

[场景宿主](../../examples/serialization/scene/host.cpp)载入模块登记的私有玩家类型，将示例版本 1 的可选字段 points 迁移为版本 2 的可选字段 score，恢复 41 后用反射改为 42，再经 MessagePack 保存并重读。宿主让协程先挂起等待作业，在关闭两个队列后排空，核对作业成功与运行时排空。Windows 在离开场景函数后关闭 DLL，通过卸载回调确认实际卸载。Web 将同一模块静态编入宿主。场景两端各连续通过 10 次；Windows 另复跑了并发读档中排空线程池的插件寿命测试 10 次。此处验证的是本版示例的 Schema 迁移，整版平台矩阵和发布验收仍待执行。

### 内存标签登记额度与失败重试

Windows x64 MSVC 共享 Release 和单线程 Emscripten 静态 Release 分别从新安装的包链接 `caors::memory`。消费程序验证了最后一个名额、名称字节上限、默认及重复标签、拒绝低于用量的配置、调高额度后的连续编号，以及必需入口的错误码。Windows 的宿主和 DLL 各用不同名称竞争最后一个名额，两侧都能取到胜出的编号，跨 DLL 专项连续通过 15 次。[消费程序](../../tests/installed_package/components/memory.cpp) · [宿主与 DLL](../../tests/memory/pmr_boundary/host.cpp)

Web 静态构建另用独立进程在首次登记长名称的第 1、2、3 次分配分别注入 `bad_alloc`。三次均返回 `not_enough_memory`，已用条数、最长名称字节数不变；撤掉故障后均取得首个编号。

两端各用全新进程将非空标签名额设为 0，再分别调用 `string_name::try_intern("cold.tag.test")` 和 `type_id_of<T>()`。前者在初始化内部统计标签时抛出 `system_error(no_buffer_space)`，后者触发 `terminate`。两项分别涉及 `caors.string_name` 和 `caors.type_identity`。这一结果复现于 `4cb77875`，随后确定这两个固定标签独立于游戏额度。

修复后，Windows MSVC 共享 Release 和单线程 Emscripten 静态 Release 均用新安装的包启动独立进程，在首次使用 Identity 前把条数和名称字节额度都设为 0。两端的字符串驻留与类型 ID 分别记入各自的内建标签，自定义用量始终为零。同前缀的自定义名称仍受限，内建与自定义 PMR 可配对释放。两项消费测试各连续通过 5 次，Windows 宿主与 DLL 的 PMR 专项连续通过 10 次。[Identity 消费程序](../../tests/installed_package/components/identity.cpp) · [Memory 消费程序](../../tests/installed_package/components/memory.cpp)

### 正式堆接入宿主的全局分配函数

单线程 Web 静态包上的[独立宿主](../../tests/installed_package/components/host_heap.cpp)将全局分配委托给 `heap_allocate`，同线程再次进入宿主分配函数时以退出码 90 结束。以 `add5017a` 构建的包返回 90。接入 P01 的独立原始后端后，同一程序成功完成 4096 字节对齐分配、首次登记长名称及零字节带标签分配。原始块和登记索引均走平台对齐分配，宿主钩子只计入外部发起的那次申请，释放后活动字节回到基线。

Windows x64 MSVC 共享 Release 与单线程 Emscripten 静态 Release 从新安装包运行独立宿主、Memory 和 Identity 三项消费测试，每项连续通过 5 次。另将正式 `heap.cpp` 和同一宿主直接编入 MSVC 的静态 CRT 可执行文件，/MT Release 与 /MTd Debug 各通过一次。Windows 的 PMR 跨 DLL 专项连续通过 10 次，基础包含检查及其自测、Memory 后端、分配器和字符串驻留回归均通过。

Web 静态宿主在链接时拦截 `posix_memalign`，分别验证普通分配失败后的计数与重试、标签注册各分配点失败后的回滚与重试。该 Web 构建的全部 11 项 CTest 通过，包含公共头、场景宿主及协议测试。[原始分配故障测试](../../tests/web/heap_allocation_test.cpp) 整版 Linux 与跨平台发布矩阵仍待执行。

### 标签累计次数跨越 32 位与 64 位边界

Windows x64 MSVC 共享 Release 和单线程 Emscripten 静态 Release 均通过[计数边界用例](../../tests/memory/backend/tag_counter_test.cpp)。两端另将正式堆实现复制到独立测试工程，仅将分配、释放计数的初值设为 `UINT64_MAX - 1`。普通堆分配 24 字节、PMR 分配 96 字节后，活动载荷为 120 字节；普通释放和跨标签释放后再完成一次分配、释放，两个次数均停在最大值，峰值为 120，活动载荷为 0，对方标签的释放次数仍为原值。

Windows 的四个线程同时对一个标签执行普通堆分配及跨资源 PMR 释放，最终各累计 4096 次。两端从新安装包构建 Memory、Identity 和替换全局分配函数的宿主，检查公开字段类型与运行结果。Windows 的后端、跨 DLL 和包含边界测试，以及 Web 的协议、场景宿主、原始分配故障测试均通过。[并发归属测试](../../tests/memory/pmr_boundary/host.cpp) · [安装消费](../../tests/installed_package/components/memory.cpp)

同机对照基线 `216f1a02`。Release 消费程序缓存同一标签的 PMR，对 64 字节、16 字节对齐的块连续申请并释放。每轮 30 万对，取 11 轮的中位数，新旧各启动三个进程交错测量。每对耗时的三个进程中位数再取中位数，Windows 单线程从 77.26 到 74.95 ns，单线程 Web 从 59.28 到 59.86 ns。Windows 四线程竞争同一标签时从 104.09 到 128.95 ns，基线三次为 96.15–266.03 ns，本次三次为 121.25–139.32 ns。该竞争样本波动较大，不能据此确定生产负载的开销。

### v0.9.0 公共头迁移对照

将 `git ls-tree -r v0.9.0 include/caors` 中的公共 `.h` 与 `6b8baaa3` 比对，33 个旧路径已移除。[升级指南](../guides/upgrade-v0-10.md)按用途列出这些入口和符号的替代方式。Windows MSVC 共享 Release 与单线程 Emscripten 静态 Release 分别在独立游戏工程内请求 Memory、Containers、Identity、Events、Data、Math Meta 和 Math Serialization 组件，将映射到的新头编入同一翻译单元，再用新入口创建和销毁带标签对象。两端均编译、链接并通过运行检查。

在 `9da1d09a` 上本机重建单线程 Web，全部 11 项 CTest 及 Chrome 158 的浏览器作业图、协程恢复、关闭排空检查通过。Windows 共享 Release 的场景宿主、两个退出期身份用例和双 DLL 身份测试全部通过。深层工作树触及 MSBuild 的 260 字符中间路径限制，三个身份测试工程各自使用较短的独立 `IntDir` 完成构建。以上为开发分支本机验证，整版 Linux 和发布矩阵仍待执行。

### 按内存标签读取名称

Windows x64 MSVC 共享 Release 和单线程 Emscripten 静态 Release 均从新安装包仅链接 Memory，读取标签 0、两个内建标签和带内嵌零字节的自定义名称。销毁输入字符串并新增 32 个名称后，旧视图仍能读取全部原始字节，重复登记所得视图地址一致。[安装消费](../../tests/installed_package/components/memory.cpp)

Windows 宿主与 DLL 竞争最后一个名额后，从两侧读取同一标签，核对内容及数据地址，跨 DLL 专项连续通过 5 次。Web 在登记成功后拦截原生对齐分配，名称查询未触发分配；原始分配故障专项连续通过 5 次。[跨 DLL 测试](../../tests/memory/pmr_boundary/host.cpp) · [Web 故障测试](../../tests/web/heap_allocation_test.cpp)

### HUD 世界坐标投影

Windows x64 MSVC 共享 Release 的 `caors.math.basic` 和单线程 Emscripten 静态 Release 的 `caors.web.protocol` 通过。两端另从新安装包仅请求 Math，验证目标在视口中心时得到预期坐标，在相机平面上时受检投影返回失败并清零输出。数学用例还覆盖两种裁剪深度约定、视口外坐标、负齐次 w、翻转视口和深度范围。[受检投影测试](../../tests/math/basic/checked_projection_test.cpp) · [安装消费](../../tests/installed_package/math_component/math.cpp)

### Data 文本的编码检查时点

调整前，Windows x64 MSVC 共享 Release 与单线程 Emscripten 静态 Release 的独立消费工程只请求 `serialization_format`。分别把两个字节 `C3 A9` 和单字节 `E9` 传给 `data::value(std::string_view)` 和记录字段名，两组都能从内存值中读回原字节。自描述 JSON 和 MessagePack 均能写出前者，均拒绝写出后者；检查字段名时字段内容固定为布尔值，以区分字段名与内容的错误。[值构造](../../include/caors/data/value.h) · [JSON 格式测试](../../tests/serialization/value/value_json_test.cpp)

调整后，Windows x64 clang-cl 静态 Release 的 Data 和 Serialization 共 11 组 CTest 通过。Windows 和单线程 Emscripten 从新安装包单独链接 `caors::data`，均能在构造文本值和发布记录时拒绝非法 UTF-8，并用合法文本完成 Diff/Patch。Data 用例覆盖多字节字符、内嵌零字节、截断编码、代理项、超出 Unicode 范围及 builder 失败后仍可发布原记录。[Data 用例](../../tests/data/value/builder_numeric_test.cpp) · [安装消费](../../tests/installed_package/components/data.cpp)

### Windows 下返回扩展对齐值的协程

在 `a0c786c3` 的 [Windows 定向矩阵](https://github.com/synchronized/caors-core/actions/runs/47857250590)中，Clang 共享和静态两种构建均在 `caors.async.runtime` 出现访问异常。本机使用同版 clang-cl 19.1.7 和 MSVC 14.41 标准库，将静态构建的问题定位到工作线程恢复返回 `alignas(64)` 值的成员协程。帧资源已提供所需对齐，但该标准库调用 Clang 内建函数转换 promise 和帧地址时传入了零对齐。Async 在此工具链上双向使用实际 promise 对齐。[帧实现](../../include/caors/async/task.h)

补充的用例让返回 64 字节对齐值的子协程挂起一轮，父协程恢复后也返回同类值。本机 clang-cl 19.1.7 的共享和静态 Release 分别连续 10 次通过含该用例的整组 Async 测试。Windows MSVC 共享 Release 的同一组测试和单线程 Emscripten 静态 Release 的协议测试也通过。[帧测试](../../tests/async/runtime/frame_resource_test.cpp)

同一提交的 [Linux 常规矩阵](https://github.com/synchronized/caors-core/actions/runs/47857239118)和 [Linux Stress](https://github.com/synchronized/caors-core/actions/runs/47857611539)在 ASan 插桩覆盖检查处发现独立类型声明测试遗漏。已为该目标接上现有 ASan 配置，并用本机 Clang 工程验证覆盖检查；这些远端运行均早于修正。

### 连续驻留名称时保留首个错误

Windows x64 clang-cl 静态 Release 的 Identity、Meta、Registration、Data 与 Serialization 共 18 组 CTest 通过。用例先耗尽名称表的文本额度，再调高额度并沿用失败状态，确认未插入名称；恢复成功状态后可获取已登记的名称。共享 Release 的独立安装消费从 DLL 调用新重载，并复验 Data 文本入口。单线程 Emscripten 的协议测试也通过。[驻留用例](../../tests/identity/string_name/intern_test.cpp) · [Identity 安装消费](../../tests/installed_package/components/identity.cpp)

### 按值保存构造签名

Windows x64 clang-cl 共享 Release 通过 Meta 的 builder、registry、type_creation、factory，以及 Registration 的 type_builder 和 Serialization 的 value 六组测试。构造句柄在编译期验证为一个指针大小且可平凡复制。副本引用同一份注解，两个调用入口均接受同代目标并拒绝另一代的同类型；工厂副本保留原始错误。候选提交逐个分配点失败后，在原候选追加另一构造签名并重试，两条签名均可枚举，原签名的注解和调用仍然有效。[签名及跨代测试](../../tests/serialization/value/bound_factory_test.cpp) · [提交重试](../../tests/meta/registry/owned_candidate_index_test.cpp)

Windows 共享库和单线程 Emscripten 静态库分别从新安装包构建原生存档消费程序，均能登记玩家类型、按值取得构造签名并创建玩家。Web 协议测试通过。[安装消费](../../tests/installed_package/components/serialization_native.cpp)

2026-12-08 在 `9b28133a` 后移除连续句柄数组，改由记录按需生成句柄。Windows x64 clang-cl 共享 Release 的 8 组回归通过，覆盖签名选择、分配失败重试、跨代拒绝、绑定工厂读档和插件生命周期。Windows 共享与单线程 Web 静态 Release 的新安装包分别通过独立的 `caors.component.serialization_native`：查找与枚举命中同一条构造记录，按值取得的句柄可创建玩家并完成 JSON、MessagePack 往返。

### 类型声明名、组合名与注册名

Windows x64 clang-cl 共享 Release 通过 Meta 的 type、registry、builder、module_lifetime 及 Registration 的 type_builder 五组测试。构造新用例时只预先驻留别名并锁定当前用量：用该别名注册容器成功，无上下文查询无法驻留原生组合名；恢复额度后，无上下文查询取得组合名，注册代仍返回原别名。现有用例同时覆盖声明冲突、两个注册代命名同一容器、编译器拼写兜底及额度恢复。单线程 Emscripten 静态 Release 的协议测试通过。[命名边界用例](../../tests/meta/type/type_test.cpp)

### Meta 注册接口与安装消费

Windows x64 的 clang-cl 共享 Release 构建通过 39 项公共头、Meta、注册、数学反射及序列化测试。独立工程从新安装的 SDK 注册结构体并按名查询其属性，同时检查旧顶级注册头已移除。四个受迁移影响的基准源文件通过编译。

单线程 Web 静态 Release 安装包在独立工程中仅包含 `caors/meta/registration.h`，经批次提交结构体和枚举，在 Node 中按类型查询枚举并读取已登记的属性句柄。此次验证覆盖注册接口迁移，整版验收仍按版本计划执行。

### 32 位累计统计、异常边界与模块依赖

2026-12-08，单线程 wasm32 回归中，普通和调试跟踪资源各重复申请、释放 1 MiB 共 4097 次。两种资源的累计申请与释放量均为 4 GiB 加 1 MiB，峰值为 1 MiB，最终活动用量为零。Web 协议与两项架构检查共 3 项通过。

Windows x64 clang-cl 共享 Release 通过全部 132 项 CTest。新安装的 Windows SDK 通过独立消费验证，覆盖两种资源的公开统计及旧共享快照头的移除。Meta 方法测试覆盖参数不匹配和原生方法抛出异常两条路径，依赖检查器覆盖 16 个顶层模块和 9 个适配器。

### 同一候选提交的场景宿主与安装消费

本次功能集成验证固定在 [818cb896b3daa7c0935b95a8fa6048a34f917bf1](https://github.com/synchronized/caors-core/commit/818cb896b3daa7c0935b95a8fa6048a34f917bf1)。[场景宿主](../../examples/serialization/scene/host.cpp)读取 JSON 旧字段 `points = 41`，迁移到 `score`，通过反射改为 42，再写入 MessagePack，读回后核对分数。宿主在作业尚未完成时关闭两个执行器，等待已接纳的作业完成，并检查 Jobs 和 Async 均已排空。动态构建还通过模块析构标记检查 DLL 在关闭时实际卸载。

| 本机配置 | 仓内验证 |
| --- | --- |
| Windows x64 clang-cl 19.1.7 共享 Release | 用 CTest 的 `--repeat until-fail:5` 运行场景宿主、Async runtime、跨 DLL 协程帧、Jobs scheduler、Meta 模块寿命、Platform 回调寿命、序列化插件寿命。7 项各连续通过 5 次。 |
| Windows x64 clang-cl 19.1.7 静态 Release | 场景宿主、Async runtime 和 Jobs scheduler 共 3 项各连续通过 5 次。场景模块静态链接。 |
| 单线程 wasm32 静态 Release | 在 Node 中运行场景宿主和 Web 协议，两项均通过。 |

Windows 两种配置分别运行[安装包验证脚本](../../cmake/caors_verify_installed_package.cmake)，各自在新安装前缀和迁移前缀重新配置、构建并通过全部 29 项消费测试。单线程 Web 按相同步骤构建[独立消费工程](../../tests/web/consumer/CMakeLists.txt)，在原安装位置通过 24 项测试，再将 SDK 移至新目录，从空构建目录重新配置后，24 项再次通过。

另将同一示例的 `host.cpp`、`module.cpp` 和 `module.h` 复制到独立 CMake 工程，仅通过已安装的 `async_jobs`、`serialization_native` 和 `platform` 组件构建。Windows 共享安装包完成含 DLL 卸载标记的全链路。单线程 Web 使用迁移后的静态安装包在 Node 中完成同一读写和排空流程。
