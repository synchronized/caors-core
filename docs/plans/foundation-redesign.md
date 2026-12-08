<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Foundation 重构开发计划

## 状态与维护边界

状态：M00 已完成基线审计，M01–M07 已进入仓内集成，当前进行 M08 跨模块与平台验收。原型到测试的对应关系和本机覆盖见 [M08 记录](../records/2026-12-05-foundation-m08.md)。M09 排在 v0.9.0 发布后。
源码基线为 `ee680d5e4bd2468e67cc7f8834d066513f3e0032`；当时工程版本为 v0.8.0。
本页是活动任务、依赖和实施状态的唯一维护入口；[v0.9.0](../versions/v0.9.0.md)维护版本范围与发布出口。

详细目标契约见[设计索引](foundation/README.md)，来源及映射见[导入记录](../records/2026-11-30-foundation-design-import.md)。
设计内保留的历史阶段、候选 API 和测试编号不代表当前实现。遇到修订冲突先检查明确的覆盖说明；仍冲突时登记决策，不能为通过编译擅自更改公共契约。

### 当前交付顺序

1. 通用 Serialization 公共头已移除 Object 管理和引用适配。字段读写使用普通反射注册，按名称创建实例的示例和动态库夹具已迁到 Meta 工厂，旧 Object 注册适配与工厂已删除。[类型注册指南](../guides/type-registration.md)
2. 插件清单解析与依赖排序已退出 CAORS。持久 GUID 和运行期整数引用已迁至宿主对象表，已有对象的多态读写已改用普通反射注册。旧对象管理器、GUID 索引及其专用适配已删除。插件管理器和资源清理作用域已移除，测试宿主显式注册模块类型并冻结 Registry，模块代码由宿主保活。注册层、分层查询快照、调用保护和注册表管理策略已移除。构建器在冻结成功后一次性移交注册代，未提交候选通过弱引用检查所属注册代。排队回调的执行与析构仍由宿主管理。模块级全局属性和函数随所属注册代冻结，构建时按模块名追加，发布后通过 `registry_ref::find_module` 查询。成员参数和结果沿用该代，最后一个持有者释放时销毁模块保存的回调。[模块参考](../reference/meta.md#metamodule)
3. Base 已提供普通堆的无大小释放、固定默认 PMR、具名标签与非传播分配器，字符串驻留表与身份表已接入。原生类型编号统一由 Base 分配，Meta 和跨 DLL 调用方使用同一入口。[当前身份设计](foundation/base.md#原生身份与驻留名称) · [M01 实施记录](../records/2026-12-01-foundation-m01.md)
4. M01 的 Result 已接入序列化和平台加载。驻留名称与标准容器别名已进入 Base，类型化 JSON 字段扫描使用暂存文本。small_vector 已迁至 Base 固定 PMR 并接入反射与序列化。动态库、Meta 注册和序列化已分别使用模块错误分类，混合注册入口保留最先发生的错误来源。跨 DLL 身份一致、失败不发布、匹配资源释放与嵌套传播是本批的验收条件。
5. Base 已接入稳定 GUID、断言、SHA-256 和标准时钟。进程级服务定位器与默认资源切换入口已移除。公开名称 `caors::memory_resource` 已统一为标准 PMR 的别名，双向适配器及其调用方已迁移。跨 DLL 释放、嵌套容器分配和跨资源移动已通过 Windows 共享库专项。平台取熵与致命诊断仍待阶段运行。[M01 实施记录](../records/2026-12-01-foundation-m01.md)
6. M04/M05 的独占对象已接入显式候选登记与冻结索引。Meta 按基类和注册代发现候选，Serialization 通过候选恢复完整派生对象后移交所有权。[候选索引回归](../../tests/meta/registry/owned_candidate_index_test.cpp)覆盖重复授权、跨代隔离，以及冻结分配失败后的继续登记和重试。[Meta 设计 MC18](foundation/meta.md)
7. M04 的显式标量转换已接入位置写入和只写属性登记，数值范围与精度沿用 Core 规则。已补充转换失败、setter 拒绝及非默认构造目标的回归用例，待本地集中编译运行。[Meta 设计 MV23 与 MC10](foundation/meta.md)
8. M04 原生路径已接入位置解析、拥有值读取、嵌套编辑与只写叶安装。中间 getter 产生的临时对象按路径保活，候选按内外顺序写回。只读权限、setter 拒绝、分支匹配和键寿命已补入用例，待集中运行。[Meta 设计 MV19–22](foundation/meta.md)
9. Sequence 的反射和序列化调用方已统一使用 `meta::cap` 绑定，已移除旧 Facade、View 和 raw ops 入口。原生批量安装和链表遍历归入内部存储实现，显式注册绑定按自己的元素映射采集和恢复。Sequence 已接入位向量的代理元素读写。原生路径可按下标编辑，持久化计划可采集和恢复布尔序列。结构编辑已接入按下标插入、删除和移动，带身份序列经 GUID 插入。deque、list、forward_list 和 small_vector 的持久化恢复沿用目标分配器，链表采集按节点顺序遍历。原生定长数组保留逐维长度。持久化计划先预检所有维度，再将构造好的候选逐元素写入目标；已补充内层长度错误的下标诊断和分配器保留用例。扩容后定位、结构修改边界、身份保持和序列化往返已补充用例，待本地集中编译运行。[Meta 设计 MC12–14](foundation/meta.md)

10. 键值映射和集合的旧视图、raw ops 及其调用方已迁移至 `cap::associative` 和 `cap::set`。新视图同时支持同步访问和适配器提供的只读前向迭代器。原生键冲突检查及完整替换归入内部存储，待集中编译运行。[MC15 命名决定](foundation/meta.md#mc15-关联容器能力命名)
11. Variant 的候选查询、位置访问和传统序列化均已接入 `cap::variant`。传统格式保留分支下标，冻结计划使用域和稳定分支 ID。已补充分支切换和模块卸载用例，待集中编译运行。[Meta 设计 MC17](foundation/meta.md)
12. 传统序列化的可空字段和嵌套值已接入 `cap::optional`。已补充错误载荷保留空状态的用例。位置重新借用时依赖所属注册代和宿主对象的寿命。[Meta 设计 MC16](foundation/meta.md)
13. 枚举的传统 JSON、DOM 和反射转换已改用 `cap::enumeration`。字段和方法参数共用登记的名称、别名及整数写入约束，传统格式保留整数，冻结计划保留名称。已补充跨符号恢复、越界和未声明值的用例，待集中编译运行。[Meta 设计 MC11](foundation/meta.md)
14. 两种枚举注册入口已将每个名称的类型化 metadata 写入同一绑定，已移除旧枚举视图和重复登记表。别名隔离、重复类型拒绝和不可移动载荷已补入用例，待集中编译运行。[枚举项 metadata](../reference/meta.md#枚举项的类型化-metadata)

## 实施原则

逻辑划分为 Base、Core、Math、Meta、Serialization、Execution、Async、Jobs，物理交付保持单一 `caors::caors` Runtime。
服务显式实例化，长寿命池与 TLS 由统一 Runtime 管理。Meta 不依赖 Serialization；Async 与 Jobs 分别依赖 Execution，彼此不依赖。
宿主负责 IO、资源、ECS、World、帧调度和领域策略。

采用附件已选方向：显式 async_runtime；await 直接返回 T、取消和异常沿既定异常通道传播，按需显式 as_result；
Jobs 使用静态 DAG，宿主选择共享或独立执行池，阻塞等待与主动帮助执行分开。
不保留旧 Gneiss API 兼容层。跨模块承诺限定于一致工具链和 ABI 配置，不扩展为跨编译器或跨版本 ABI。

按完整迁移阶段改动。先确定要保留的能力和调用方去向，成组删除已确定退役的接口，同步落地替代实现、仓内调用方、CMake 和测试。阶段内允许工作分支暂时无法编译。首条本机编译链路覆盖原生记录、不可变 Value 与自描述 JSON 读写，见[本批编译记录](../records/2026-12-01-foundation-value-serialization.md)。原生默认构造与就地恢复已接入相同计划，已接入只读字段的构造函数与工厂绑定，下一批接入候选安装。Object 的领域对象管理和 Plugin 的发现、编排、运行期卸载管理退出 Foundation。CAORS 保留基础所有权、反射和动态库加载能力。
现有对象、容器、分配器与性能计划先逐项关联；未完成事项不能因导入新设计而自动记为完成或取消。

阶段结构和调用方迁移落定后，再在本机集中编译、链接并修复问题。阶段验收覆盖替代路径、数据兼容和资源释放，需要远端验证成果时再推送并运行相应 Actions。
对于迁移前后仍有相同操作、且性能会影响取舍的路径，可先记录本机基准，迁移完成后在同一机器、构建配置和负载下复测。

### M04 反射能力登记

原生描述与注册记录已分离，类型视图可独立借用原生描述。旧互斥分类与登记状态查询已迁移，调用方式见[反射参考](../reference/meta.md)。

内置能力表归入 `meta/cap`。外部协议通过类型 Builder 向目标注册代登记完整绑定，宿主与共享库按同一 Contract 查询。接口与迁移示例见[反射参考](../reference/meta.md#自定义-capability)。

### M05 序列化迁移取舍

以下是对 `7b31982f` 的源码核对及建议实施顺序。设计目标见[序列化契约 R07A–F](foundation/serialization.md)，发布范围见[v0.9.0](../versions/v0.9.0.md)。

| 游戏场景 | 已有实现与差异 | 建议取舍 |
| --- | --- | --- |
| 加载关卡、创建对象、应用编辑器修改 | 冻结 Plan 已有 `capture`、`construct`、`restore_into`、`replace`。原地恢复可能保留失败前已成功的 setter 写入；整值替换先构造候选，安装阶段遵循目标自身的写入保证。显式传入冻结计划的 JSON、MessagePack 入口直接接受原生对象并共用已绑定字段。通用反射读写仍使用旧注册表。[Plan 公共接口](../../include/caors/serialization/plan_set.h) | 复用同一份已编译的字段、策略和构造绑定。创建、原地修改和整值替换保留各自的失败语义。当前显式添加和查询根已足够支撑首条链路，可达子节点查询与操作授权分别处理。 |
| 人工维护配置、工具交换文档、批量写存档 | 普通 JSON 已有文本读写；不可变 `core::value` 已有独立的自描述 JSON 编解码。逻辑 Reader 可借用 Core Value。MessagePack writer 已直接编码字节，冻结 Plan 可从字节读入配置，普通格式解析返回不可变 Value。[MessagePack 入口](../../include/caors/serialization/messagepack.h) · [Value JSON](../../include/caors/serialization/json.h) · [MessagePack](../../include/caors/serialization/messagepack.h) | 保留普通 JSON 的可读形状、按需构树和直接写出的能力。优先复用扫描、数值处理、缓冲和输入限制，把字段选择交给 Plan。两种 JSON 有不同用途，调用方显式选择。 |
| 存档字段和类型随版本演进 | 旧 `field_schema` 同时描述原生属性名、写出名和数字 ID；普通配置使用登记的字段名或别名。现有 MessagePack 对象写出用字段名作键。新 Record 以稳定逻辑名标识字段，具名类型保留 GUID，身份序列的元素保留 GUID。[旧字段模型](../../include/caors/serialization/field_schema.h) · [MessagePack 编码](../../src/caors/serialization/messagepack/messagepack_writer.cpp) | 新数据模型使用稳定名称。若有实际旧样本依赖数字 ID、枚举数值或 Variant 分支下标，在旧格式读入边界按源版本映射成新名称或稳定分支标记。覆盖旧样本所需的兼容不等于保留整套旧 API。 |
| 同一类型既可按命名字段又可按序列保存 | 新 Plan 已支持显式选择、注册代 Codec 和歧义诊断。[现行选择规则](foundation/serialization.md#现行策略选择) · [策略测试](../../tests/serialization/value/plan_codec_test.cpp) | 延续已确认的规则。显式选择优先，其次注册代 Codec，其余要求唯一默认候选。新增一种反射能力时，已有存档形状不能因遍历顺序而悄然改变。 |
| 场景对象持有另一个对象或引用资产 | 冻结 Plan 区分拥有对象和身份引用，前者按已授权的实际类型保存内容，后者只读写 GUID。[身份引用测试](../../tests/serialization/value/reference_graph_test.cpp) | 保留两种所有权语义。资产查找、加载时机和引用失效策略由宿主决定，读一个引用无需遍历整个对象图。 |
| 离线升级资产、修复持久化路径 | 每一版冻结契约决定字段集合，历史数据通过源版本 Schema 和不可变值迁移。设计还要求脱离旧原生代码的 Data Schema、相邻版本迁移和路径映射。[数据契约](../../include/caors/serialization/data_schema.h) · [设计 R07E/F](foundation/serialization.md) | 用一个有源、目标 Schema 的字段改名样本贯通数据和持久化路径，验证后再扩展规则。保留版本验收项；多文档事务、文件覆写和 Prefab 冲突处理归宿主。 |

M05 已接通原生配置、离线存档及历史契约三条路径。普通配置与多态场景示例使用同一冻结 Plan；自描述 JSON 和 MessagePack 可往返全部逻辑种类；不带类型标记的历史配置可按旧快照读入，跨相邻版本同时迁移数据和持久化路径。调用方式和固定编码见[序列化参考](../reference/serialization.md#离线契约与格式往返)。相机配置示例已使用冻结计划和[数学记录](../reference/math.md#冻结计划的具名记录)。序列化基准和分配样本已迁至冻结计划。M08 已将命名元数据、属性默认值和 Codec 采集迁入不可变 Value。MessagePack 原生入口统一要求 Plan。可变 DOM 及其迁移回调已退役，保留未知字段的工具直接编辑不可变值。原生分支访问继续使用 `meta::cap::variant`。

冻结计划在编译时绑定已枚举的实例属性和原生存储操作。类型通过 record 元数据声明记录策略，field 元数据直接附在属性声明上。Plan 保存属性句柄及类型级权限，执行时由 `property.bind(host)` 沿冻结索引中的继承路径调整地址。[属性绑定](../../src/caors/meta/property_binding.cpp) · [记录与字段注解](../../include/caors/serialization/plan_set.h)

#### 无 Plan 原生调用方与旧字段 Schema 的退役条件

`serialization::type_schema`、`schema_view` 和 `find_schema(type)` 已移除，改用类型与属性的 `metadata().find<T>()`。公开的原生对象读写已统一到冻结 Plan。旧位置 Codec 和测试对私有字段调度的调用已移除。多态工厂、元组、具名字段和版本迁移已通过冻结 Plan 验证。多态封装由逻辑节点读取，普通 JSON 和 MessagePack 的冻结计划继续使用格式后端。旧序列化上下文及外部引用调度接口已移除。离线 `data_schema` 继续描述逻辑数据，普通 JSON／MessagePack 解析为 `core::value` 时也无需原生注册代。

| 仓内调用方 | 迁移判断 |
| --- | --- |
| 示例、序列化基准、安装包使用方 | 相机、多态场景和基准已使用 Plan。安装包使用方通过同代属性绑定和显式根读写 JSON。嵌套记录数组也可保持旧样本的字段名、数值和数组顺序。[安装包用例](../../tests/installed_package/consumer/main.cpp) · [嵌套配置用例](../../tests/serialization/core/nested_struct_test.cpp) |
| 数据版本与动态上下文 | 迁移范围从首份由冻结 Plan 生成并归档契约的数据开始。字段改名、新增字段的初始值、结构变化与路径映射由相邻版本规则承担。旧调度生成的数据不列入兼容验收，已移除旧字段别名、反序列化时隐式写入属性默认值和未知字段收集列表，重复字段默认报错。借用视图通过业务登记的只写 Codec 保存快照；通用恢复使用拥有型存储，多态构造仍须保留宿主的所有权约束。[跨版本存档](../../tests/serialization/value/record_migration_test.cpp) · [视图快照](../../tests/serialization/codec/builtin_string_view_test.cpp) |
| 旧注册与格式后端 | 物理 Reader/Writer 已按对象边界和单字段描述工作，冻结 Plan、数学具名记录 和基准直接写出均已解除对整份旧 Schema 的依赖。旧注册在提交时校验字段并保存类型登记标记。跨翻译单元的字段查询使用类型或属性的元数据，写出使用冻结 Plan。[跨模块用例](../../tests/meta/cross_module/cross_module_test.cpp) · [数学记录](../../include/caors/integration/math_serialization.h) · [Reader](../../include/caors/serialization/reader.h) · [Writer](../../include/caors/serialization/writer.h) |

冻结 Plan 通过同一套 `writer` 事件采集和写出，JSON、MessagePack 与不可变值提供 `reader_node`。普通配置直接写到可复用缓冲，格式输入先建立索引再预检，节点支持重复和乱序访问。原生对象构造由冻结的构造绑定或业务 Codec 执行。[统一执行协议](foundation/serialization.md) · [实现与用例](../../tests/serialization/value/plan_io_test.cpp)

旧记录契约导出和双记录表迁移入口已移除，离线快照与迁移链统一使用 `data_schema`。普通 JSON／MessagePack 后端保留；旧 DOM Reader、文本调试 Writer 与通用字段写出入口已移除。本批改动待集中编译和测试。

旧静态 Codec 查询和字段回调表已移除。版本相关的 Codec 由调用方选择对应注册代的 Plan。插件分离、快照所有权和版本选择的迁移用例待本批集中验证。旧配置校验与默认值写回接口已移除。业务约束继续通过反射属性元数据查询。

## 批次与依赖

主线为 M00 → M01 → M02 → M03 → M04 → M05；Math 可在 Base 就绪后推进。
M06 在 Base/Core 对应契约就绪后可与 Meta/Serialization 分开实施；M07 的 Async、Jobs 分别依赖 M06。
M08 汇总所有分支的专项验证，达到[版本门槛](../versions/v0.9.0.md#发布门槛)后进入发布收口。Gneiss 在 v0.9.0 发布后启动 M09。
M00 基线审计已完成。M01 的内存边界与 M02 的 Core 所有权、擦除存储、Arena 和字节预算已通过 Windows 共享库专项。任务队列和同步订阅已迁移，MessagePack 输出已接到 Core 字节缓冲。专用池按真实负载评估。Math 的 GLM 类型与坐标约定、变换、几何、具名记录和安装包消费见 [Math 仓内验收](../records/2026-12-05-foundation-math.md)。

M03 已实现 13 类值、严格相等与结构哈希、路径、八种补丁操作、逆补丁和确定性差异，并接入集合构建器与精确数值转换。仓内调用方已迁出旧可变 DOM，路径编辑、补丁失败保留原值与两种格式往返均已通过[本机专项验收](../records/2026-12-05-foundation-base-core-value.md)。M04/M05 的注册代与冻结计划已接通原生恢复、格式及历史迁移。M06 的[手动执行器](../reference/tasks.md#execution-手动执行器)与[固定线程池](../reference/tasks.md#execution-线程池)已共用容量、续体许可及排空规则。[串行执行器](../reference/tasks.md#execution-串行执行器)已接入底层投递和续体许可，发布顺序与关闭行为见[本机验收](../records/2026-12-05-serial-executor.md)。三个执行器已接入[执行上下文查询](../reference/tasks.md#execution-执行上下文)。[定时器](../reference/tasks.md#execution-定时器)已接入原生定时线程和 Web 轮询，到期、取消与关闭竞争见[专项验收](../records/2026-12-05-execution-timers.md)。M07 已完成 [P09 帧寿命与恢复原型](../records/2026-12-05-async-frame.md)。任务与外部生产者可以登记到子作用域，父任务可[等待整组清理](../reference/tasks.md#等待一组工作)，共享等待者可独立撤回。[睡眠与超时](../reference/tasks.md#睡眠与超时)已接入 Execution 定时服务。任务组合、静态 Jobs 图、并行算法与协程适配已完成[本机 P10/P11 与组合验收](../records/2026-12-05-async-jobs.md)。M00–M08 已随 v0.9.0 发布，最终提交与制品验收由[版本发布记录](../records/2026-12-06-v0.9.0-acceptance.md)维护。

| 批次 | 任务与交付物 | 依赖及出口 |
| --- | --- | --- |
| M00 基线审计 | 固定头文件、实现、测试、示例、基准与 Gneiss 调用点清单；逐 API 分类；需求覆盖表、冲突清单、基线测试记录与迁移目录草案 | 首批入口；每项有去向及证据，决定 Plugin/Object 归属并定位所有 P0 风险 |
| M01 Base | 统一 result/error、Native TypeID、StringName；标准 PMR、固定默认资源、allocator 传播和嵌套容器；基础资源生命周期 | M00；P01/P02 通过，跨 DLL 分配和释放、异常清理及嵌套分配通过 |
| M02 Core/Math | memory_block、erased_storage、owned_object、unique_function/delegate/signal、字节缓冲与预算、arena 标记与失效及 pool；引入固定版本 GLM 和 TRS 约定 | M01；P04 的基础存储原型通过；所有权、借用失效、重入及数学边界测试通过 |
| M03 Value | 13 类不可变 Value；独立于 Meta；共享树、严格相等/哈希、身份序列；Path/Patch/Diff | M02；补丁失败不发布部分结果，路径与身份冲突可诊断，值树无 Meta 依赖 |
| M04 Meta | native_descriptor、Registry builder/freeze/generation；纯拥有且只移动的 Any、显式 clone、借用 Ref/Locator；Property/Method/Capability 与 DSL | M02/M03；P03/P04/P05 通过；内部按目标文档 M0–M8 顺序推进，不能与本表批次混用 |
| M05 Serialization | 显式授权和策略选择；提前编译 plan_set；Capture/Construct/RestoreInto/Replace；Reader/Writer；JSON/MessagePack；Data Schema、相邻版本迁移及 Path Mapping | M03/M04；P06/P07 通过，失败候选销毁、递归计划、格式与历史 Schema 测试闭环 |
| M06 Execution | executor_ref/work_item、有限队列、串行与手动执行；接纳/continuation 许可；accepting/draining/stopped；timer 与 Web poll | M01/M02；P08 通过，投递失败不消费任务、不在提交栈内执行，已接纳工作能收口 |
| M07 Async/Jobs | Async：惰性单消费者 task、scope/join、外部 completion、取消与超时；Jobs：同步 noexcept CPU job、静态 DAG、有限 pump 和取消终态 | M06；两条路径分别通过 P09/P10 与 P11，再完成组合测试，不建立模块互依赖 |
| M08 清理与全量验收 | 实施并验收 Platform MVP；迁移自有消费者、删除替代完成的旧入口；公共头/安装消费、共享与静态链接、DLL、sanitizer、平台、性能和文档 | M01–M07；Platform MVP、P12 及所需平台通过，无已知严重生命周期或并发缺陷，迁移清单无悬空项 |
| M09 Gneiss 验收 | 实际下游完成 Schema→场景对象→异步资源→Jobs Transform→Game executor 发布→destroyWorld 取消与 drain | v0.9.0 已发布、Gneiss 选用该版本后启动；以真实下游运行记录完成 M09 |

### M08 Platform MVP

本批次已完成[设计清单](foundation/platform-design.md#mvp-清单)和五种必需配置的本地专项验收。公开行为见 [Platform 参考](../reference/platform.md)，各工具链的运行结果见 [M08 专项记录](../records/2026-12-05-foundation-m08.md#platform-mvp)。

1. 先归并 `caors/config.h` 的平台判断，统一 OS、架构、编译器前端、ABI 与标准库的编译期探测。用现有 Execution 后台线程开关和 `platform::shared_library` 动态库开关核对原有行为，特别验证 clang-cl 的前端与 ABI，以及单线程 Web 的配置。
2. 实现系统页大小、进程可用核心数和基础指令集查询。核心数反映进程可用范围，指令集判断考虑 OS 是否允许使用；平台信息不可取得时按设计表达未知或返回错误。测试覆盖可用与不可查询路径，避免写死开发机配置。
3. 补齐公共头注释、API 参考和基础单测，在 Windows x64（MSVC、clang-cl）、Linux x64（GCC、Clang）与单线程 Emscripten 验收。按平台记录编译和实际运行结果，全部通过后关闭该批次。

### M00 首批工作包

1. 将上述源码 SHA、工具链、链接模式、依赖版本与测试命令写入独立 Record。复跑实际基线；v0.8.0 历史发布结果只作参考。
2. 从 `include/caors/{core,memory,math,meta,object,plugins,serialization,tasks,events,value,registration,traits,platform,adapters}` 及对应实现、测试、示例、CMake/安装入口建立清单。该列表只是审计入口，不等于未来目录方案。
3. 对每项使用 RETAIN、REFACTOR、REPLACE、MOVE、REMOVE、DEFER、ADD 分类，填写来源、消费者、替代物、迁移批次、测试与删除条件。检查 Gneiss 的实际版本和调用点，确认 Object/Plugin 能力保留或退出的理由。
4. 建立“来源文档 ID + 章节 + 原测试 ID → 实现任务 → 测试 → 证据”覆盖表。保留历史测试编号；不同文档的重号不合并。逐项追溯历史需求，未覆盖项显式列出。
5. 固定逻辑模块到公共头、实现、测试和 CMake 目标的映射，检查 include 环、Runtime 唯一性、导出符号及宿主边界。先设计再迁移，不预设八个独立动态库。
6. 输出首批 P01/P02/P04 原型任务、失败标准与后续决策入口。基础契约未稳定前，不启动依赖它们的大范围替换。

### 各批内部实施顺序

- Base/Core：先身份与内存，再拥有存储和可调用对象，再缓冲与预算。allocator-aware pair/嵌套对象、非传播 copy/move/swap、跨 DLL 释放必须单独验证。
- Math：先锁定 GLM 版本和公共宏，再别名与几何辅助，最后迁移调用点。固定右手系、列向量、Local T*R*S、World parent*local 与深度范围；覆盖负缩放、非均匀缩放、剪切和非有限值。
- Value：先基本类型和共享不可变存储，再集合/身份序列，再路径和原子补丁，最后 diff。字段名由值拥有，不加入 field GUID。
- Meta：先描述符和注册存储，再 freeze 与记录稳定性，再 Any/Ref，再能力和属性/方法，最后 DSL 与迁移。Any 拷贝删除，clone 失败显式返回；不可移动对象和多继承视图地址必须覆盖。
- Serialization：先策略和计划图，再构造/恢复执行，再格式与 Schema，最后迁移。执行期不隐式编译计划；策略已选择后验证失败不悄悄换路径；区分类型递归和表示循环。
- Execution/Async/Jobs：先投递与许可状态机，再各自操作生命周期，最后取消、提前完成、关闭与 Web。timeout 触发取消并等待清理，不强制销毁仍可能被回调访问的帧。

详细候选签名与测试清单由[各专题](foundation/README.md)维护，本页不建立第二套 API 声明。

### 迁移目录草案

沿用单一 `caors::caors` 安装目标。下表是迁移目的地，尚未创建的入口随实现和消费者一起加入。
目录分别相对于 `include/caors/`、`src/caors/` 和 `tests/`；生成版本头继续由现有 CMake 目标管理。

| 逻辑模块 | 公共头及实现目录 | 主要验证位置与依赖 |
| --- | --- | --- |
| Platform | `platform/`，沿用现有动态库入口 | 平台探测、运行时查询与 Web 降级测试。编译期探测独立，运行时查询使用系统 API |
| Base | `base/`，收拢身份、错误、内存和容器 | `tests/base/`；保留现有跨 DLL 身份、PMR 夹具。Base 不引入上层模块 |
| Core | `core/`，其中 `core/value/` 维护不可变值、Path 和 Patch | `tests/core/`；覆盖所有权、事件、值树及与 Base 的资源契约 |
| Math | `math/` | `tests/math/`；依赖 Base 与锁定的 GLM，格式适配在 Serialization 侧验证 |
| Meta | `meta/` | `tests/meta/`；显式 Registry 依赖 Core/Base，不反向引入持久化策略 |
| Serialization | `serialization/` | `tests/serialization/`；计划执行依赖 Meta/Core，历史 Schema 可脱离当前 Registry 读取 |
| Execution | `execution/` | `tests/execution/`；从 Tasks 拆出投递、定时器和排空，依赖 Core/Base |
| Async | `async/` | `tests/async/`；依赖 Execution，单测独立驱动 runtime 与外部 producer |
| Jobs | `jobs/` | `tests/jobs/`；依赖 Execution，静态 DAG 不调用 Async；组合测试由上层驱动 |

跨库、安装消费和 Web 测试保留独立目标。每批移动后检查公共头独立包含及安装导出，
执行跨库夹具时由宿主与插件加载同一共享 Runtime。

### 旧 Tasks 的退役顺序

仓内 Tasks 的公共头、实现和专属构建入口已删除。普通投递、宿主示例、Web 和调度基准已迁至 Execution；安装包协程、DLL 回调取消及多等待者完成基准已迁至 Async。外部宿主的源码迁移与真实业务验收仍归 M09。[迁移对照](../reference/tasks.md#从旧-tasks-迁移) · [验收记录](../records/2026-12-05-tasks-retirement.md)

## P0 原型门槛

编号沿用[来源原型表](foundation/migration-and-validation.md)。P01 已执行宿主与两个 DLL 的共享身份、冲突和失败重试子项，P02 已执行标准 PMR 跨 DLL 子项，P04 已执行稳定对象、内联及堆存储子项。工具链、失败边界及剩余验证见[M00 记录](../records/2026-11-30-foundation-m00.md)。P08 的[手动执行器用例](../../tests/execution/manual_executor/manual_executor_test.cpp)覆盖队列满时重试、两个执行器之间的续体、关闭与外部生产者竞争；[线程池用例](../../tests/execution/thread_pool/thread_pool_test.cpp)覆盖多 worker 并发、在途工作、池内拒绝自 join 与池外等待退出。
每项必须提交最小代码、失败路径测试、工具链配置、观察结果与决策；仅“可编译”不足以解除门槛。

| 编号 | 必须解决的问题 | 阻塞批次 |
| --- | --- | --- |
| P01 | 跨 TU/DLL Native Identity 与碰撞/共享规则 | M01 及后续 Meta |
| P02 | 跨 DLL PMR 与嵌套分配、对称释放 | M01/M02 |
| P03 | Registry freeze 事务、稳定地址与 Generation | M04 |
| P04 | Any/Owned Object、SBO、不可移动类型和多继承 | M02/M04 |
| P05 | Capability 跨 DLL 与静态初始化 | M04 |
| P06 | 递归计划、构造绑定与失败清理 | M05 |
| P07 | 格式/Schema 完整逻辑往返 | M05 |
| P08 | Executor 接纳、continuation 与 drain | M06 |
| P09 | 协程帧寿命与 symmetric transfer | M07 Async |
| P10 | completion、取消和提前完成竞争 | M07 Async |
| P11 | DAG 内存可见性、取消和 pump | M07 Jobs |
| P12 | Web 单线程完整执行链路 | M08 仓内[浏览器验收](../records/2026-12-05-async-jobs.md#m08-复验p12-浏览器单线程)已通过，M09 另验实际下游 |

## 待解决事项与决策出口

以下是实施前的明确问题，不是默认延期。未解决时阻塞对应批次；本轮不凭候选文本宣告冻结。

| 问题 | 处理方式及恢复条件 |
| --- | --- |
| Plugin/Object 与历史计划归属 | 已确定对象拥有与动态库加载留在 CAORS、领域对象管理及插件编排归宿主。[逐声明审计](../records/foundation-m00-api.md)列出已核对入口及删除条件；其他模块与宿主调用链仍待核实。旧计划的文件级去向见[M00 记录](../records/2026-11-30-foundation-m00.md)，实际替代及消费者迁移完成后方可删除 |
| result/expected、身份算法、PMR 标签/相等语义 | M01 对比标准能力与现有实现，结合 P01/P02 固定契约及 ABI 配置 |
| SBO 尺寸、移位与借用失效、signal 嵌套 emit | M02/M04 按最新修订制作 P04 和重入原型；32 字节只作候选，不能提前写成 ABI 承诺 |
| GLM 与可选分配后端 | GLM 引入前记录用途、替代方案、锁定版本和构建影响；mimalloc 非默认新增依赖，自定义 size_class_pool 后续范围按审计确认 |
| MessagePack 扩展、JSON 非有限值/64 位整数、历史 Schema | M05 固定精确编码、golden fixtures 与 Schema 快照依赖，再完成往返和迁移测试 |
| continuation 许可、关闭接纳边界、完成竞争、Jobs 公平性 | P08–P11 验证既接纳工作和外部回调在关闭时的清理路径，不能用普通队列容量代替续体保证 |
| 性能阈值 | M00/M08 建立可复现基线后确定预算与退化阈值；没有数据时不承诺具体提升比例 |
| macOS、Web pthread、sanitizer 支持 | macOS ARM64 待环境可用后验证；Web pthread 不在本次范围。逐工具记录支持性与替代验证，不记为已通过 |
| Gneiss 领域细节 | M09 开始前与实际下游实现对齐；领域设计未定或仓库不可用时记录为 M09 待办，验收依据为真实集成证据 |

已接受方向若需要改变，应补充独立 ADR 并更新相关契约；同等优先级的冲突须明确决策后继续。

## 验证与完成标准

按 L0 公共头/安装消费编译、L1 契约、L2 模块组合、L3 ABI/平台、L4 性能、L5 Gneiss 分层验证。
新行为增加对应测试；机械迁移复用有效测试，不为每个包装函数堆叠重复测试。
保留来源 BT/MT/CT/VT、Meta、Serialization 与 EV/AV/JV 等测试族的完整追踪，具体编号以专题契约为准。

必须覆盖 Windows x64 MSVC 与 clang-cl、Linux x64 GCC 与 Clang、Emscripten 单线程。
现有 windows-clang preset 使用的编译器身份需实际核实，不能以名称代替 clang-cl 验证。
共享/静态、跨 DLL、分配器与插件代码寿命、关闭竞争及适用的 ASan/UBSan/TSan/LSan 各写专项证据。
首轮不支持任意运行时插件卸载；Registry/能力回调引用的模块代码保持有效直到约定结束。

性能结果放在 `benchmarks/results/`，同时记录 v0.8.0 与直接 C++/适当对照的成本，包含分配数、峰值内存、尾延迟、争用、WASM 体积和编译成本。
延期必须写清未完成项、原因、恢复条件和是否阻塞；v0.9.0 的必需平台与 P0 仓内原型须在发布前验收。

每批完成后更新当前 Reference、公共头注释、示例与必要的迁移说明；详细命令和结果另建 Record。
只有任务交付物、相应验证和消费者迁移均完成，才能将本页批次改为已完成。

## 分支与交付节奏

设计已从 `docs/v0.9.0-foundation-plan` 接入实施分支，M00 首批记录见[审计证据](../records/2026-11-30-foundation-m00.md)。
已从最新 main 建立 `feature/foundation-redesign` 临时集成分支，按上述批次提交可评审变更；需要隔离时使用短期子分支，不建立长期 develop。
保持每个落入 main 的批次可构建、可测试，避免长期同时公开两套拥有/异步语义。
高风险批次在合并前完成专项和受影响平台常规 CI，不为每个中间提交重复运行全矩阵。

功能进入 main 且满足[版本门槛](../versions/v0.9.0.md)后，才建立 `release/0.9.0` 收口版本元数据、CHANGELOG 和发布证据。
不提前修改工程版本、打标签或声称发布；实际操作遵守[开发流程](../guides/development.md)与[发布流程](../guides/release.md)。
