<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Foundation 首条原生记录与不可变值链路

本批在 `feature/foundation-redesign` 实现显式记录授权、冻结注册代、可达字段的采集计划，以及 `caors.value` v1 自描述 JSON 双向转换。接口与用法见[原生记录采集](../reference/serialization.md#从原生记录采集不可变值)。

## 本机证据

Windows x64，`windows-msvc-debug`。通过 `scripts/msvc.ps1 -Action configure` 初始化 MSVC，随后以 5 个并行作业编译和链接 Runtime 及以下 13 个目标，最终构建退出码为 0。

| 范围 | 目标 |
| --- | --- |
| 记录采集、JSON 读写、旧序列化 | `caors_serialization_value_test`、`caors_serialization_core_test` |
| Core 存储与值树 | `caors_core_foundation_storage_test`、`caors_core_value_test` |
| 事件与任务 | `caors_events_core_test`、`caors_tasks_task_test`、`caors_tasks_execution_context_test`、`caors_tasks_thread_pool_test`、`caors_tasks_executor_test`、`caors_tasks_request_test`、`caors_tasks_coroutine_test` |
| 动态库消费者 | `caors_pmr_boundary_test`、`caors_callback_lifetime_test` |

编译暴露了旧 MessagePack 无效 UTF-8 夹具对字节缓冲头部插入的依赖，夹具现按实际字节顺序追加。新夹具覆盖同代和跨代输入、嵌套成员与按值 getter、十三类值、保留名称、重复字段、严格数值、预算和错误字节位置。

## 原生构造与就地恢复批次

同一台 Windows x64 主机以 `windows-msvc-debug`、5 个并行作业集中编译链接 Runtime 和 5 个目标，最终构建退出码为 0。目标为 `caors_serialization_value_test`、`caors_serialization_core_test`、`caors_core_value_test`、`caors_meta_property_test`、`caors_meta_value_test`。

新增用例涉及按值 getter 与 setter 的部分记录、必需字段、同符号整数范围、错误路径、只读输入、候选析构、缺少默认构造和名称驻留权限。所有用例只编译链接。运行期副作用、析构次数和内存资源归属仍需阶段实测。

## 显式构造函数与工厂批次

本机 `windows-msvc-debug` 以 5 个并行作业成功编译、链接 Runtime 以及 `caors_serialization_value_test`、`caors_serialization_core_test`、`caors_meta_property_test`、`caors_meta_value_test`，构建退出码为 0。新增夹具覆盖嵌套只读字段、移动参数、不可移动结果、零参数工厂、冲突与错配、错误传播和异常清理。此批只验证编译链接，参数生存期、错误路径、失败时的分配释放及运行时行为仍待执行验证。

## 整值替换与属性位置

同一 Windows x64 主机以 `windows-msvc-debug` 编译、链接 Runtime 和上述四个 Meta、Serialization 目标，退出码为 0。新增用例覆盖直接赋值、只移动对象、跨 PMR 资源安装、消费自身拒绝、跨注册代和只读位置的预检、工厂失败、右值 setter 拒绝及失败编辑跳过写回。本批只完成编译链接，调用次数、内存资源归属和失败后的原值均待阶段运行验证。

## 不可变值批量编辑

在同一 Windows x64 主机上用 `windows-msvc-debug` 编译链接 Runtime、`caors_core_value_test` 和 `caors_serialization_value_test`，退出码为 0。新增用例覆盖八种操作、后续操作失败时保留原树、按键种类区分映射项、身份序列的重排与内容修改、逆补丁与差异往返。阶段运行验证待执行，大序列重排的性能尚未测量。

## 可变构建器与精确数值转换

`windows-msvc-debug` 编译链接 Runtime、`caors_core_value_test` 和 `caors_serialization_value_test`，退出码为 0。原生记录采集已从临时字段数组切换到记录构建器。新增夹具覆盖字段名所有权、临时资源释放、身份冲突、映射键种类，以及有符号和无符号 64 位端点、单精度有效位、次正规数、非有限值转整数。以上断言等待运行验证。

## 顺序容器元素位置

`windows-msvc-debug` 成功编译链接 Runtime、`caors_meta_value_test`、`caors_serialization_value_test` 和 `caors_serialization_core_test`。新用例覆盖扩容与插入后的下标重定位、清空后重新可用、只读元素的 span 和只读自定义模型。尚未执行运行断言。

## 位置序列的采集与恢复

本机 `windows-msvc-debug` 编译链接 Runtime、`caors_serialization_value_test`、`caors_serialization_core_test`、`caors_core_value_test` 和 `caors_meta_value_test`。新增夹具覆盖移动元素的工厂绑定、固定长度、错误下标、字段 setter、目标资源保留以及排除借用序列。编译链接通过，错误路径、容器安装和资源归属仍待运行验证。

随后执行 `scripts/msvc.ps1 -Action build -Preset windows-msvc-debug -Jobs 5` 对全部默认目标做增量编译链接。首次止于两个 MessagePack 旧夹具调用已移除的字节缓冲接口。改为借用截短视图及扩容补零后，同一命令退出码为 0。构建覆盖示例、公共头自包含、测试程序及跨 DLL 目标；本批未执行 CTest、基准或远端工作流。

## 唯一键映射与集合

初版在 Windows x64 编译链接了 Meta Value、Serialization Value、Core 与 Container 四个测试目标。增加运行时比较器夹具后，MSVC 的构造类型特征对捕获 lambda 给出了错误的肯定结果。策略检查改用实际值初始化表达式，最终只复编了该夹具的目标文件，退出码为 0。最终源码的整体链接、比较器等价冲突、失败时的工厂调用次数和资源归属，均待迁移结束时集中验证。

## 待验范围

按本阶段约定只编译、链接。运行时往返、跨 DLL 生命周期与分配释放的断言尚待执行，P06/P07 和版本验收仍需运行证据。身份序列等策略仍待继续集成。平台矩阵、实际 Gneiss 迁移和版本发布门槛见[活动计划](../plans/foundation-redesign.md)。

## 2026-12-02 普通配置格式批次

Windows x64，`windows-msvc-static-debug`。本机以 MSVC 编译并运行 Serialization 的 value、core、container、pointer、polymorphic、codec、math、api 和 messagepack 九个测试目标，共 247 个用例、3092 条断言通过。

同一份关卡配置经冻结 Plan 读取手写 JSON，并以稳定字段名写出 JSON 和 MessagePack。用例覆盖非必需字段缺失、显式 null、嵌套记录及数组、位向量根、64 位无符号整数上界、浮点精度、预算和失败字段路径。旧容器读取的资源传播用例覆盖共享临时资源上的嵌套数组，已验证其缓冲在 reader 使用期间保持有效。[配置用例](../../tests/serialization/value/plan_io_test.cpp) · [资源传播用例](../../tests/serialization/container/resource_test.cpp)

本批验收限于 Windows 静态调试构建的序列化模块。MessagePack 后端迁移、跨平台运行及版本验收继续按[整合计划](../plans/foundation-redesign.md)推进。

## 2026-12-02 MessagePack 字节路径

同一 Windows x64 主机以 `windows-msvc-static-debug` 编译并运行九个 Serialization 目标，250 个用例、3201 条断言通过。关卡样本逐字节对照固定编码，以冻结 Plan 直接恢复，并用旧 DOM 编解码器交叉检查。另覆盖对象字段数从 15 到 16、从 65535 到 65536 的头部变化，以及跳过未知字段时的格式与预算检查、根值后的尾随字节和共享栈资源的结果寿命。[配置样本](../../tests/serialization/value/plan_io_test.cpp) · [格式测试](../../tests/serialization/messagepack/messagepack_test.cpp)

## 2026-12-02 记录字段与持久化路径迁移

Windows x64 的 `windows-msvc-static-debug` 构建通过，九个 Serialization 测试目标共 254 个用例、3266 条断言通过。自描述存档样本的根契约保持第 4 版，玩家统计从第 1 版升至第 2 版。旧值 77 从 `player.legacy_score` 迁至 `player.score`，持久化路径解析到同一值，当前游戏类型经冻结 Plan 恢复。样本还覆盖删除路径、缺失非必需字段、递归记录、名称冲突和预算失败。旧 DOM 的迁移回调由 Runtime 分派，原有 JSON、DOM 和 MessagePack 回归覆盖其行为。[离线迁移用例](../../tests/serialization/value/record_migration_test.cpp) · [当前契约](../reference/serialization.md#迁移存档字段和持久化路径)

## 2026-12-02 玩家序列的字段和路径迁移

在 Windows x64 上以 `windows-msvc-static-debug` 构建九个 Serialization 测试目标，运行对应可执行文件，共 255 个用例、3314 条断言通过。三名玩家的分数 12、48、77 按原顺序经当前 Plan 恢复，第三名玩家的持久化路径从 `players[2].legacy_score` 迁至 `players[2].score`。同一用例覆盖空序列、删除字段、错误元素的下标诊断、标量序列复用、深度及节点预算，并检查身份序列与位置契约冲突时的失败行为。[玩家序列用例](../../tests/serialization/value/record_migration_test.cpp)

## 2026-12-02 冻结 Plan 导出记录契约

Windows x64 的 `windows-msvc-static-debug` 构建通过，九个 Serialization 测试目标共 257 个用例、3357 条断言通过。旧版自描述 JSON 使用手工历史契约和当前 Plan 导出的目标契约完成迁移。根保持第 4 版，玩家统计升至第 2 版，导出的逻辑字段名为 `score`，原生属性登记名为 `runtime_score`。递归队伍用例在释放计划集和注册代后检查记录、元素 GUID 及精确标量种类。嵌套的未版本化记录、可空值和定长序列分别验证了导出失败时的字段路径。[导出与迁移用例](../../tests/serialization/value/record_migration_test.cpp)

## 2026-12-02 M05 序列化本机验收

Windows x64，MSVC 19.41。在 `windows-msvc-static-debug` 与 `windows-msvc-debug` 分别构建并运行全部九个 Serialization 测试目标。每种链接方式均通过 265 个用例、3543 条断言。两个构建中的多态场景示例均从 JSON 恢复出派生玩家类型和等级 12。单独安装共享库后，用独立 CMake 工程通过 `find_package(caors CONFIG REQUIRED)` 编译、链接并运行离线消费者，普通 JSON 的有符号 64 位整数上界经自描述 MessagePack 往返保持相等。

| 出口 | 本机验证内容 |
| --- | --- |
| P06 递归计划、构造绑定、失败清理 | 递归队伍按冻结计划完成采集和恢复；嵌套构造参数按登记顺序绑定，错误输入定位到字段，工厂抛异常时临时参数与候选分配被释放。[递归队伍](../../tests/serialization/value/record_migration_test.cpp) · [工厂与清理](../../tests/serialization/value/bound_factory_test.cpp) |
| P07 格式与历史契约 | 十三类值经自描述 MessagePack、JSON 往返；固定字节样本区分记录和映射、整数符号。递归序列能在配置的 256 层边界读回，低一层的预算拒绝同一输入。普通配置超过字节上限时读取失败，宿主保留原值。[格式样本](../../tests/serialization/messagepack/value_messagepack_test.cpp) · [配置边界](../../tests/serialization/value/plan_io_test.cpp) |
| 历史资产与持久化路径 | 从独立快照读取无类型标记的旧 JSON。带元素身份、映射键和分支标记的路径跨两次字段改名仍定位原值。自定义迁移提交前校验目标结构，缺少自定义路径映射时返回 unresolved。[离线用例](../../tests/serialization/value/data_schema_test.cpp) |

此记录验收 M05 的 Windows 本机出口。M08 仍需在旧 Meta、Math 与 DOM 消费者完成迁移后清理旧接口，并运行跨平台、sanitizer 和版本级验证。新旧接口在迁移期并存。[整合计划](../plans/foundation-redesign.md#批次与依赖)

## 容器批量操作随能力绑定迁移

Windows x64、MSVC Debug，静态库通过 15 组 CTest（9 组 Serialization 和 6 组 Meta）；共享库通过相同测试以及插件类型身份、模块生命周期测试，共 17 组。同一个原生数组可由序列或自定义映射绑定分别恢复，覆盖元素或身份操作后会禁用原模型的批量替换。目标比较器冲突、原生分配器以及旧 context 指针读写通过现有回归。[多能力恢复用例](../../tests/serialization/value/plan_codec_test.cpp) · [身份绑定用例](../../tests/meta/sequence/sequence_test.cpp) · [键冲突用例](../../tests/serialization/value/plan_keyed_test.cpp)

## 2026-12-03 单精度数学记录与相机配置

`windows-msvc-debug` 和 `windows-msvc-static-debug` 均编译并通过
`caors.math.basic`、`caors.math.meta`、`caors.serialization.math` 和 `caors.serialization.value`。
两个构建的 `caors_example_math_serialization` 均写出并读回完整相机配置。固定样本验证旧行主序矩阵经原生对象转为新记录；
新格式另以 JSON 和 MessagePack 往返非对称矩阵，错误列数被拒绝。此批覆盖现有单精度类型，
GLM 迁移及其他标量类型的存档契约仍属后续工作。[记录格式](../reference/math.md#冻结计划的具名记录)

## 2026-12-03 双精度和整数数学记录

Windows MSVC Debug 共享库与静态库各通过 `caors.serialization.math` 和 `caors.serialization.value`，相机示例均读回位置 `(0, 2, 5)`。32 个公开数学类型均可作为采集与原地恢复的根类型一起冻结。JSON 与 MessagePack 往返覆盖双精度非对称矩阵、有符号包围盒和无符号向量，保留双精度有效位与 32 位整数端点。[数学记录回归用例](../../tests/serialization/math/math_record_test.cpp)

## 2026-12-03 序列化基准调用方迁移

Windows MSVC Debug 下构建并运行 `caors_benchmarks 3`。普通 JSON、MessagePack 和原生对象产生相等的角色记录，分配样本完成各 1,000 次操作。此次运行用于验证基准入口与资源作用域，未生成耗时基线。[样本统计范围](../guides/benchmarking.md#分配统计)

旧 JSON DOM 与按计划读取普通 JSON 共用词法游标。Windows MSVC Debug 的共享库与静态库均通过 Serialization 的 API、Container、Core、Math、MessagePack 和 Value 六组 CTest。旧 DOM 的用例覆盖 64 位整数端点、指数表示、溢出和非法数字，同时复验 Unicode 代理对、重复键、深度和尾逗号策略。[旧 JSON 读取回归](../../tests/serialization/core/read_test.cpp)

## 2026-12-03 移除 Meta 元数据、Codec 和常用读取路径的旧 DOM 依赖

命名元数据、属性默认值和传统 Codec 的采集结果使用 `core::value`。共享库模块生命周期用例在卸载提供 Codec 的插件后继续访问已返回的字符串。[模块用例](../../tests/meta/module_lifetime/host.cpp)

带 context 的 MessagePack 默认先索引并校验原始字节，再向宿主写入。旧 DOM 解析器也复用此索引，只在整份输入合法后分配结果。JSON 的缺字段宽松策略直接使用文本 reader。固定样本覆盖首次出现的重复字段、未知子树中的重复键与数值溢出、深度上限，以及格式非法时目标保留原值。上述普通读取对结果内存资源的分配次数为零。[MessagePack 用例](../../tests/serialization/messagepack/messagepack_test.cpp) · [JSON 用例](../../tests/serialization/core/read_test.cpp)

Windows x64 MSVC Debug 共享库全量构建通过，81 组 CTest 全部通过。静态库通过 11 组相关 CTest，覆盖 Meta 构建器和属性、Registration 初始化，以及 Serialization 的 API、Codec、容器、Core、Math、MessagePack、多态和值。共享库基准可执行程序以 3 次迭代完成运行，此次仅验证入口。

显式 DOM 的查询、按字段 ID 修改旧对象、保留未知字段，以及宿主的可变迁移回调仍使用旧类型。这些接口的退役范围决定最终删除条件。仓内历史样本来自测试夹具，宿主实际资产尚未核对。

## 2026-12-03 退役可变 DOM 编辑接口

删除 `caors/meta/value/variant.h`、实现和 `schema_migration_ops`。旧存档使用已登记的字段别名或源版本 Data Schema 读取。原生 `std::variant` 继续由 `meta::cap::variant` 访问。解析和采集现在返回独立持有的不可变值，位置 Codec 可直接返回采集结果。[当前接口与兼容边界](../reference/serialization.md#读取不可变值)

固定 JSON 和 MessagePack 输入都能把旧名 `points` 读为现有字段 `score`。带两个 `id` 的原生配置沿用首次匹配，显式解析不可变记录时报告重复名称。嵌套字段和字符串在释放解析用栈后仍可读。[字段别名回归](../../tests/serialization/core/read_test.cpp) · [固定字节与生命周期](../../tests/serialization/messagepack/messagepack_test.cpp)

Windows x64 MSVC Debug 共享库全量构建及 81 组 CTest 全部通过，静态库的 9 组序列化测试全部通过。在全新前缀安装共享库后，5 组下游消费测试全部通过，已验证安装目录中没有旧 DOM 头文件。兼容性验证使用仓内固定样本，尚未覆盖项目外的实际存档。

## 2026-12-03 冻结计划接收原生宿主并复用反射绑定

在同一份冻结计划下，原生宿主和同代反射借用通过相同的 JSON、MessagePack 入口。关卡样本覆盖改名字段、排除的临时字段、固定字节和错误宿主类型，跨代属性绑定被拒绝。兼容读取沿已登记属性检查嵌套未知字段。Windows x64 MSVC Debug 共享库全量 81 组 CTest 通过，静态库的 Meta Value、Serialization Core 和 Serialization Value 三组通过。相机配置和独占多态对象两个示例均完成读写往返。[普通格式用例](../../tests/serialization/value/plan_io_test.cpp) · [属性权限用例](../../tests/meta/value/any_ref_access_test.cpp)

## 2026-12-03 统一字段 Schema 和命名元数据查询

字段 Schema 从类型化元数据读取。命名元数据按键查询统一到 `metadata_set::find`，覆盖类型、属性、方法和枚举项。跨 DLL 用例在插件注册层发布后读取命名值并统计 Schema，分离后检查原 Schema 视图失效、再次按名称查询返回空指针、计数恢复到宿主基线。[注册用例](../../tests/serialization/core/registration_test.cpp) · [模块生命周期](../../tests/meta/module_lifetime/host.cpp)

Windows x64 MSVC Debug 共享库完成全量构建，81 组 CTest 全部通过。

## 安装包和嵌套记录的无 Plan 调用方迁移

安装包消费工程使用独立注册代和同一显式根查询属性、写入及读回普通 JSON。固定输入按旧写出顺序提供不同于往返样本的字段值。嵌套记录数组从无 Plan 写出迁到 Plan，保留原 JSON 的逐字节断言并验证读回两条记录。Windows x64 MSVC Debug 共享库全量 81 组 CTest 通过；在全新前缀安装及重定位后，两次独立消费构建各通过 5 组测试。样本范围限于仓内字段和格式。[旧调度退役条件](../plans/foundation-redesign.md#无-plan-原生调用方与旧字段-schema-的退役条件)

## 格式后端解除对类型级字段 Schema 的依赖

JSON 读入用预计字段数预留暂存空间，实测输入含两个成员时，提示为一或四均可读取。冻结计划进入记录时使用编译好的字段数，写出、不可变记录和六种具名数学 Codec 均按字段描述发送事件。Windows x64 MSVC Debug 共享库全量构建和 81 组 CTest 通过，包含独立公共头编译、数学 Codec 和跨模块回归。基准程序重新构建并运行 3 次迭代，仅验证调用链。[字段数提示用例](../../tests/serialization/core/utf8_test.cpp) · [旧调度退役条件](../plans/foundation-redesign.md#无-plan-原生调用方与旧字段-schema-的退役条件)

## 从冻结 Plan 生成的第一版存档升级到第二版

第一版 Plan 写出普通 JSON、MessagePack 和独立的契约快照。销毁第一版计划集和注册代后，两种格式用保存的源契约解码为相同的逻辑值。第二版使用同一记录 GUID，将字段 `points` 改为 `score`，为新增的必需字段 `lives` 写入 3。原字段路径可以映射到新位置，第二版原生对象恢复为 `score == 73`、`lives == 3`。[跨版本回归](../../tests/serialization/value/record_migration_test.cpp)

字段描述已移除旧名称和旧编号。跨翻译单元用例在一处登记属性，在另一处冻结计划、导出字段并写出 JSON。Windows x64 MSVC Debug 共享库完成本地构建，全量 81 组 CTest 通过。[跨翻译单元回归](../../tests/meta/cross_module/cross_module_test.cpp)

## MessagePack 原生入口统一为冻结 Plan

删除无 Plan 和接收旧 context 的原生 MessagePack 重载。独立解析器继续从完整字节构造拥有数据的不可变值。MessagePack 回归覆盖记录、异质 tuple Codec、带稳定 ID 的分支、位置序列和格式错误时保留宿主。small_vector 的 JSON 和 MessagePack 往返分别检查目标容器和元素的分配器。旧字段调度中的默认值写入、未知字段收集状态和默认重复键首次匹配已退役。[MessagePack 回归](../../tests/serialization/messagepack/messagepack_test.cpp) · [容器资源](../../tests/serialization/container/small_vector_test.cpp)

配置通过 Plan 局部恢复时，未提供的字段保留当前值。选择忽略未知 JSON 字段时，嵌套重名、溢出或截断输入在修改宿主前失败。离线用例在原始 MessagePack 文档中修改已知字段，验证保存后未知子树仍相等。[字段覆盖与失败边界](../../tests/serialization/core/read_test.cpp)

Windows x64 MSVC Debug 共享库全量构建通过，81 组 CTest 通过。全新安装和重定位的下游工程各通过 5 组测试，覆盖 JSON 和 MessagePack Plan 往返，以及旧 MessagePack 重载的编译期排除。[安装包消费](../../tests/installed_package/consumer/main.cpp)

## JSON 原生入口统一为冻结 Plan

普通记录、GUID 向量、嵌套向量和位向量经冻结计划读写普通 JSON。直接写出的记录覆盖缩进、换行转义及复用外部缓冲区。旧静态 Codec、多态构造和借用存储用例通过具体后端验证原有行为。[记录读写](../../tests/serialization/core/write_test.cpp) · [容器读写](../../tests/serialization/container/vector_test.cpp)

Windows x64 MSVC Debug 共享库构建通过，CTest 全量 81 组通过。原安装目录与重定位目录分别通过 5 项消费测试，公有头编译断言覆盖带 Plan 的原生 JSON 读写与被移除的旧重载。[安装包消费用例](../../tests/installed_package/consumer/main.cpp)

### 2026-12-03 冻结 Plan 的读写协议

普通配置、不可变值与 Codec 已共用逻辑读写协议。格式 Reader 持有解析后的标量和成员索引，支持输入释放后乱序读取。路径和时间使用显式 Codec，数学类型采用具名记录。显式选择的借用字符串和序列分别要求稳定存储和等长可写缓冲。原生指针和智能指针仍按 SA12 处理，字段被选中且缺少持久化策略时，计划编译返回字段路径。[计划与格式用例](../../tests/serialization/value/plan_io_test.cpp) · [字段授权用例](../../tests/serialization/value/plan_capture_test.cpp)

Windows x64 MSVC Debug 共享构建通过，CTest 81/81。安装包在原位置和重定位后分别通过 5/5 项消费测试。Windows Clang Debug 编译并运行现有基准程序。旧的通用反射读写、静态自定义 Codec、外部引用及动态工厂仍有字段调度调用方；整体退役须先迁移这些调用及其所有权、错误回滚用例。此项仍阻塞旧调度的删除。

在同一台机器，用相同的 MSVC Debug 消费程序分别链接迁移前与本批安装包。对含一个 float 和一个 int 的记录预热后，复用同一个缓冲区每批写出 1,000 次 JSON，每进程测 7 批，两版交替各运行 3 次。旧版与本批均输出 26 字节，每批在显式跟踪的输出和暂存资源上均新增 0 次分配。三次进程中位数的中位数分别为 18.40 和 19.20 微秒/次；样本范围有重叠，发布时间性能仍需优化构建数据。

### 2026-12-03 借用视图的持久化边界

复核 SA12 后，冻结 Plan 移除了上一批引入的外部字符串存储和可写缓冲选项。测试分别以默认策略和显式 Scalar／Sequence 选择请求写出与读回，验证借用视图在构建阶段被拒绝。另用业务只写 Codec 采集短生命周期的文本和元素，销毁源存储后恢复到拥有型字符串和向量；同一 Codec 的构造、原地恢复与替换请求均被拒绝。[文本与序列快照](../../tests/serialization/codec/builtin_string_view_test.cpp) · [记录内的借用序列](../../tests/serialization/container/sequence_test.cpp)

Windows x64 MSVC Debug 共享库构建通过，CTest 81/81。原安装位置与重定位后的消费测试分别通过 5/5。
