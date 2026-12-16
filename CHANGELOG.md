<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 变更记录

本文件记录面向使用者的变化。未发布内容进入 Unreleased，发布准备时移入带版本和日期的章节。
本次建立变更记录，不追补未经核实的历史版本；工程版本不等同于已经发布。
准备与发布步骤见[发布流程](docs/guides/release.md)。

## Unreleased

## v0.16.0 — 2026-12-16（alpha 源码）

- Meta 的 `type.properties()`、`methods()`、`find_property()`、`find_method()`、`find_overloads()` 和
  `invoke()` 默认包含可见的继承成员。已移除 `member_search`，原来传 `include_bases` 的调用删去第二个参数。
  **需要保持本地语义的调用即使能编译也要迁移**，例如手动遍历基类时改用 `type.declared().properties()`，
  只调用本类型的方法用 `type.declared().invoke(...)`。枚举按基类在前、同一类型按登记顺序返回。
  派生声明隐藏祖先的整组同名方法，独立分支的同名方法须从具体基类查询。
- 属性和方法的 `get_owner_type()` 改为 `get_declaring_type()`。属性的 `get_type()` 仍返回属性值的类型。
  属性句柄、成员范围和操作表布局有变化，运行库、宿主和插件须一起重新编译。
  详见[属性与方法](docs/reference/meta-properties-and-methods.md)。

Meta 的成对访问入口有源码不兼容变化。自定义能力绑定请按下表迁移。**旧的无后缀只读回调现已改名，可写回调沿用无后缀名称**，请同时检查读取和写入调用点。容器 Traits 的同名重载保持不变。

| 接口 | 原只读 / 可写 | 新只读 / 可写 |
|---|---|---|
| sequence、tuple 操作表 | `element` / `mutable_element` | `element_const` / `element` |
| optional、variant 操作表 | `value` / `mutable_value` | `value_const` / `value` |
| associative 操作表 | `find` / `find_mutable` | `find_const` / `find` |
| owned_object 操作表 | `address` / `mutable_address` | `address_const` / `address` |
| proxy 成员调用槽 | `const_call` / `mutable_call` | `call_const` / `call` |
| 自定义位置模型 | `borrow_const()` / `borrow_mutable()` | `borrow_const()` / `borrow()` |
| 属性和位置权限 | `const_borrow` / `mutable_borrow` | `borrow_const` / `borrow` |
| 位置权限查询 | `const_borrowable()` / `borrowable()` | `borrowable_const()` / `borrowable()` |

顺序容器回调类型 `const_element_fn`、`mutable_element_fn` 改为 `element_const_fn`、`element_fn`。
proxy 成员调用槽的 `const_function_type`、`mutable_function_type` 改为 `call_const_fn`、`call_fn`。
详见[读写访问命名](docs/design/naming.md#meta-读写访问命名)。

- Meta 删除仅按 ID 登记基类的 `.base(type_id)`。原生继承请将 `.base(type_id_of<Actor>())` 改为
  `.base<Actor>()`，确保登记时生成只读和可写的向上转换。

- Meta 缺少基类的登记错误从 `registration_errc::missing_parent` 改为 `registration_errc::missing_base`，
  数值仍为 15，错误消息改为 `missing base`。使用旧枚举名的代码需同步更新。

- Meta 重载组有源码不兼容变化。`meta::overload_set` 改为 `meta::overloads`，`group.overloads()` 改为
  `group.methods()`。可直接遍历 `group` 或调用 `size()`、`empty()`、`at(i)`。请同步重编译运行库、宿主和插件。

- 模块登记空属性名或空函数名时，错误码从 `invalid_argument` 改为 `invalid_field`，与类型成员登记一致。
  传入空函数指针时立即返回 `invalid_argument`，不登记该函数。重复方法仅在同名且签名相同时返回 `duplicate_method`。

- Meta 访问接口有源码不兼容变化。`any_ref`、`argument`、`invoke_result` 的 `try_get<T>()` 改用
  `try_cast<const T>()`，`try_get_mutable<T>()` 改用 `try_cast<T>()`。请传入对象类型，去掉引用限定。
  属性按值读取的 `property::try_get` 保留。`invoke_result::mutable_value()` 和 `metadata_set::find_mutable<T>()`
  分别改用 `value()` 和 `find<T>()`。能力视图的 `is_mutable()` 改为 `writable()`。
- 自定义容器 Traits 用同名重载区分只读和可写宿主。把 `mutable_element`、`mutable_value`、`mutable_first`、
  `mutable_second`、`mutable_alternative`、`find_mutable` 分别改为 `element`、`value`、`first`、`second`、
  `alternative`、`find`。只读重载仍可单独使用。旧名称不会提供写权限，迁移时请验证写入路径。
  详见 [Meta 访问与适配](docs/reference/meta-properties-and-methods.md)。

## v0.15.0 — 2026-12-16（alpha 源码）

- 内置依赖采用目录级默认值，按需检查父工程指定的版本。自举和依赖缓存共用
  `CAORS_BUILD_CACHE_DIR`、`CAORS_BUILD_OFFLINE` 和 `CAORS_BUILD_LOCK_TIMEOUT`，兼容原有选项。
- 构建工具迁至 [caors-build v0.1.0](https://github.com/synchronized/caors-build/tree/v0.1.0)，CAORS 仍提供同名安装组件。父工程应先用
  `find_package(CaorsBuild 0.1...<0.2 CONFIG REQUIRED)` 加载工具，移除与运行库版本相同的要求。
  离线构建请按[依赖指南](docs/guides/third-party-dependencies.md#首次准备和离线构建)额外准备工具归档或指定安装包。

## v0.14.0 — 2026-12-15（alpha 源码）

- 序列化字段后端改用 `begin_field(std::string_view name)`。移除 `field_schema.h`、`field_schema`、`field_id`、`format_features` 和 `features()`。自定义读写后端须更新重写签名、删除能力查询并重新编译。字段名的借用期见[字段后端](docs/reference/serialization.md#字段后端)。

- 移除 `caors/meta/property_accessor.h`、`property_accessor` 和 `compile_property_accessor()`。原 `compile_property_accessor(field).get_ref(ptr)` 改为 [`field.get_ref_unchecked(ptr)`](docs/reference/meta-properties-and-methods.md)，仍需传入声明类的子对象地址。需要宿主校验时使用 `get_ref(host)`。宿主和插件需一起重新编译。
- `meta::type` 和 `meta::module` 的 `find_method(name)` 现在返回按登记顺序的首个 `meta::method`。
  原有重载组查询改为 [`find_overloads(name)`](docs/reference/meta-properties-and-methods.md)。尤其要检查仍可编译的 `find_method(name).invoke(...)`，它只调用第一项。需要自动匹配时改用 `find_overloads(name).invoke(...)` 或直接按名 `invoke`。宿主、插件和运行库须一起重新编译。
- 属性登记拒绝带类型的空指针。属性、方法、构造函数、工厂和枚举项支持直接传入多条注解，也可通过[登记代理](docs/reference/meta.md#metadata)添加。
- Meta 属性和方法统一通过模板参数绑定成员指针。移除运行期成员指针重载、`property_readonly()` 和显式属性类型名参数。模板登记的[属性偏移](docs/reference/meta-properties-and-methods.md)仅对可常量初始化且平凡可复制的标准布局聚合计算，其他情况返回 0。见[登记迁移指南](docs/guides/type-registration.md#从旧版迁移)。
- 序列化诊断字段 `plan_error::type_guid` 更名为 `plan_error::stable_id`，类型改为 `caors::stable_type_id`。详见[迁移指南](docs/guides/type-registration.md#从旧版迁移)。
- Identity 为 [11 个标量](docs/reference/traits.md#规范标量名称与持久身份) 和 [14 个常用库类型](docs/reference/traits.md#常用库类型的名称与持久身份) 固定名称和 GUID。`caors/identity/type_name.h` 已移除，改用 `caors/identity/type_declaration.h`。Meta 默认组合名随之变化，例如 `std.vector<int>` 变为 `std.vector<i32>`。按旧名称查找或持久化了这些类型的自定义 GUID 的应用需显式迁移。
- Meta 统一通过 `registry_builder::type<T>` 提交类型和枚举，使用 `build()` 发布只读注册代。删除直接注册、手动冻结和原始类型 GUID 入口。
  查询前须保存注册代，临时 `registry_ref` 不再提供借用视图。
  `meta::type` 缩为两个指针，所有宿主、插件和嵌入视图的消费者须一起重建。详见[迁移指南](docs/guides/type-registration.md#从旧版迁移)。

- 持久类型身份下沉至 Identity。使用 `caors::stable_type_id` 和[新的声明方式](docs/reference/traits.md)。
  移除 `caors/identity/type_guid.h` 和 `caors/meta/stable_type_id.h`，请包含 `caors/identity/stable_type_id.h`。
  将原名称和身份特化合并为 `caors::type_declaration_traits<T>`，声明头为 `caors/identity/type_declaration.h`。
  用 `caors::declared_stable_type_id<T>().value()` 替代 `declared_type_guid<T>()`。数学声明头改为
  `caors/integration/math_type_declaration.h`，CMake 组件仍为 `caors::math_identity`。宿主、插件及消费者需一起重新编译。
  GUID 标量编码和已有数学类型的身份值保持不变。

## v0.13.0 — 2026-12-15（alpha 源码）

- 新增[固定轴 XYZ 欧拉角转换](docs/reference/math.md#变换和投影)，输入为弧度，拒绝非有限值。
- [异步字节预算](docs/reference/tasks.md#异步字节预算)可显式等待上限增长，默认仍拒绝超限申请。

- **破坏性变更**。Base、Platform、Events、Diagnostics 的公共声明统一到 `caors`。
  CMake 目标和包含路径保持不变。见[升级指南](docs/guides/upgrade-from-v0-12.md)。
- 新增[编辑器工厂](docs/reference/data.md)和[旋转等价、受检包围盒变换、反向深度视锥](docs/reference/math.md)。

- [有界追踪](docs/reference/diagnostics.md#有界捕获与逻辑区间)支持跨线程逻辑区间、瞬时事件和独立捕获，内存诊断新增拥有型存活记录快照。
- [作业节点计时](docs/reference/jobs.md#节点观测)区分依赖、排队和执行，job_run_options 布局变化要求宿主与插件共同重编译。
- 修复 tracking_resource 重置统计时丢失仍在用的字节数。

- 新增 [Logger 快捷接口](docs/reference/diagnostics.md#频道和路由)、字面量格式串、按需计算、调用位置和控制台接收端。旧有四级数值不变，处理日志等级的穷举分支需覆盖 trace 和 fatal。
- [日志路由](docs/reference/diagnostics.md#频道和路由)支持静态频道、显式绑定和分段过滤，固定缓冲新增正文截断、分类计数及关闭水位。日志记录和入口布局有变，宿主与插件需要一同重编译。

- [持久类型身份](docs/reference/meta.md#持久类型身份)支持显式登记、跨代解析以及复用 GUID 的存档编解码。
- [引用位置与迁移](docs/reference/serialization.md#引用位置与迁移)支持恢复结构化地址、保活迁移回调代码，拒绝把未映射字段当作根。

- [规范编码 v1](docs/reference/serialization.md#规范编码-v1)提供逻辑值的确定性 MessagePack 字节与根可达契约的 SHA-256 摘要。

- [差异计算](docs/reference/data.md#差异输出预算)可分别限制结构工作量和输出操作数。
- [Data](docs/reference/data.md#身份序列锚点)支持按 GUID 锚点生成序列插入与移动操作，并支持[持久逻辑路径](docs/reference/data.md#持久逻辑路径)编解码。

- [构建依赖](docs/guides/third-party-dependencies.md)支持显式选择源码或安装包，独立的 CaorsBuild 提供离线源码缓存函数。

- [跨模块构建配置](docs/reference/platform.md#跨模块构建配置)新增 `abi_configuration`，供宿主与插件在绑定类型前核对构建差异。
- [Platform](docs/reference/platform.md#进程环境) 新增 `read_environment`，返回拥有型 UTF-8 值，区分变量缺失、空值及读取失败。

- [作业调度](docs/reference/jobs.md#作用域持有的作业)新增作用域提交、清理通知与可选的失败取消策略。
  `job_run_options` 布局改变，使用作业接口的库、插件与调用方须一起重编译。

- 新增[拥有型诊断报告](docs/reference/error.md#跨模块诊断报告)，支持有界原因链、UTF-8 截断及插件卸载后的诊断读取。

- [异步任务](docs/reference/tasks.md#睡眠与超时)新增非抛出睡眠、超时及动态共享操作组合，
  [作业观察](docs/reference/jobs.md)新增 `try_await_job`。`operation_failure` 增加接纳原因，
  传递该类型的库和调用方须一起重编译。

- 新增[非抛出结果观察](docs/reference/tasks.md#非抛出观察)和
  [单消费者外部完成](docs/reference/tasks.md#外部完成通知)，支持独占值交付。
  `completion_source` 布局改变，完成后不再保活结果。使用这些类型的库、宿主和插件须一起重编译。

- 新增 [`caors::budget_queue`](docs/reference/tasks.md#异步字节预算)，支持有界 FIFO 异步申请、
  取消和关闭。调整限额或归还凭证时自动推进等待队列。

- 新增固定容量的 [`caors::byte_writer`](docs/reference/core.md#固定容量的受控写入)，可绑定字节预算，
  后端完成后直接发布实际写入的前缀。失败或确认取消时丢弃内容。

- [字节预算](docs/reference/memory.md#字节预算)新增 `set_limit()` 和 `snapshot()`。
  降额保留已有凭证，超额时拒绝新的正额度申请。

- [字节缓冲](docs/reference/core.md#按容量限制字节缓冲)可绑定 `memory_budget`，新增 `try_reserve`。
  扩容及冻结复制检查峰值，非空切片保留原分配的额度。`byte_buffer` 布局已变化，调用方及插件须同步重编译。

- **破坏性变更**。Memory、Identity、Containers、Execution 的 C++ 声明移入 `caors`。
  例如 `caors::memory::allocator<T>` 改为 `caors::allocator<T>`，`caors::execution::executor_ref`
  改为 `caors::executor_ref`。类型名称和 GUID 的[定制点](docs/reference/traits.md)也移入根命名空间。
  头文件路径和 CMake 组件目标保持不变。更新调用方和模板特化后，宿主、库与插件须一起重编译。
- **破坏性变更**。Core、Data、Async 的公共声明移入 `caors`。移除原命名空间限定，
  `data::path_error`、`data::patch_error` 分别改为 `caors::value_path_error`、`caors::value_patch_error`。
  Meta 原生路径继续使用 `caors::meta::value_path`。头文件路径与 CMake 组件名保持不变，库、插件和调用方须一起重编译。
- `caors::error` 的成功值使用 `error{}`，状态判断用 `.ok()` 或 `.failed()`。
  原先的 `if (status)` 对 error 应改为 `if (status.failed())`。result 的布尔转换仍表示成功，
  两类的 `.succeeded()` 都改为 `.ok()`。见[错误处理](docs/reference/error.md)。
- 新增可独立安装的 [CaorsBuild](docs/guides/build.md#单独使用-caorsbuild)。
  未设置 BUILD_SHARED_LIBS 时，AUTO 在支持的桌面平台和 Android 默认构建共享库。需要静态库时显式选 STATIC。
- 新增[反向深度投影](docs/reference/math.md)及[当前读数和峰值统计](docs/reference/diagnostics.md)。

## v0.12.0 — 2026-12-13（alpha 源码）

- Jobs 支持类型化运行参数、分块算法组合、变换与前缀扫描，以及显式预算内的结构化子图。静态图可在提交时绑定多个执行域。
- Execution 增加第三方续体席位、持续 Driver 及带容量、权重与并发限制的 Lane。升级时用同一版本头文件和运行库重编宿主与插件。[Jobs 使用参考](docs/reference/jobs.md)

## v0.11.0 — 2026-12-12（alpha 源码）

- Jobs 新增手动调度器 `scheduler{manual_drive}`、同步执行 `execute_inline(graph)` 和定向推进 `scheduler::pump(run, budget)`。既有执行器构造与跨图 `pump(budget)` 可继续使用。宿主和插件请随库重编，新入口需要配套的运行库。[升级指南](docs/guides/upgrade-v0-11.md)
- 修复 Jobs 在执行器预留期间替换图句柄时可能占错图的问题，并修复 MSVC Debug 下接纳工作区等内存分配失败可能终止进程的问题。[接纳回滚](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/2026-12-12-jobs-admission-consistency.md) · [其他受影响的分配路径](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/2026-12-09-jobs-baseline-preflight.md)

## v0.10.0 — 2026-12-08（alpha 源码）

- Meta 移除 `registration_errc::already_exists`。检查注册冲突的代码应按实际返回的 `duplicate_id`、`duplicate_name` 等具体错误处理。数字 6 为旧诊断保留，序列化仍使用自己的 `serialization::errc::already_exists`。

- 普通与调试跟踪资源的累计次数和字节改为 64 位饱和计数，调试违规次数同样饱和。32 位宿主及插件须随 Runtime 重编统计结构和资源类型。

- Meta 的四个公共头 `argument.h`、`parameter.h`、`match_kind.h` 和 `invoke_result.h` 移到 `caors/meta/`。直接包含这些头的代码请将 `#include` 路径中的 `caors/meta/call/` 改为 `caors/meta/`。

- 序列化字段读写器移除字典、条目、键和值的八个 `begin/end` 回调。自定义字段后端应删除相应的 `override`，使用这些类的宿主和插件须随 Runtime 重编。存档 Map 使用冻结 Plan 或逻辑值编解码。[序列化参考](docs/reference/serialization.md#容器和分支的存档表示)

- Meta 移除延迟注册队列和 `registry.init()`。宿主直接调用模块注册函数，用 `validate()` 校验或用 `freeze()` 结束写入。[升级指南](docs/guides/upgrade-v0-10.md#直接调用模块注册函数)

- Meta 统一用 `make_any<T>(args...)` 原位构造拥有值，用 `make_any(type)` 按运行期类型值初始化。旧的 `any::from` 和 `any::default_construct` 调用需要迁移。[升级指南](docs/guides/upgrade-v0-10.md#创建反射拥有值)

- 类型、枚举与批量注册入口从 `caors::registration` 迁至 `caors::meta::registration`，聚合头改为 `caors/meta/registration.h`。直接使用方法注册选项时，包含 `caors/meta/registration/method_options.h`。[升级映射](docs/guides/upgrade-v0-10.md#替换已迁移的公共头)

- 构造和工厂签名可按登记顺序遍历。`type.constructions().match(source, args)` 返回与方法重载相同的匹配分类，区分无匹配、唯一命中和歧义，存档 Plan 按值保存选中的句柄。[升级指南](docs/guides/upgrade-v0-10.md#核对游戏侧行为)

- `meta::type` 统一通过 `bases()` 枚举直接基类，移除 `parent()` 和 `parent_id()`。[升级指南](docs/guides/upgrade-v0-10.md#核对游戏侧行为)

- Meta 查询头改为 `caors/meta/resolve.h`。游戏通过冻结代的 `resolve` 取得类型，注册代码通过 `registry` 成员检查登记结果和继承关系。[升级指南](docs/guides/upgrade-v0-10.md#核对游戏侧行为)

- HUD 和编辑器可通过 `math::try_project_point()` 将世界坐标投影到视口，并识别相机平面或无效视口导致的失败。[数学参考](docs/reference/math.md)

- 内存面板可通过 `memory::memory_tag_name(tag)` 查询标签的原始名称，视图在共享 Runtime 的寿命内有效。[标签与分配归属](docs/reference/memory.md#标签与分配归属)

- 内存标签的分配、释放次数统一按 64 位累计，到上限后保持最大值。32 位 Web 消费方须随 Runtime 重新编译。[标签统计](docs/reference/memory.md#标签与分配归属)

- 宿主可将全局 `new/delete` 委托给普通堆。堆载荷和标签索引均从平台对齐分配器取得内存，避免递归进入宿主。[普通堆](docs/reference/memory.md#普通堆)
- 游戏可在运行时设置内存标签数与单名长度上限。插件可通过 `try_register_memory_tag()` 处理超额，名额已满时仍能取得已有标签。Identity 的两个内建标签单独保留，游戏额度设为零仍可使用类型 ID 和字符串驻留。[标签与分配归属](docs/reference/memory.md#标签与分配归属)

- 编辑器可通过 `caors::memory_containers` 保存存活分配及其标签和源码位置，场景释放后仍可查看。已有记录数组接口也改为在索引锁外扩容。[用法](docs/reference/memory.md#保存存活分配快照)
- 游戏可独立请求 `math_identity`，在编译期读取 37 个内建数学类型的既有名称和 GUID。[类型声明用法](docs/reference/math.md#只读取数学类型的名称与-guid)
- 安装包可独立请求 `jobs` 与 `async_jobs`，分别用于 CPU 作业调度和协程等待作业图。[组件用法](docs/reference/jobs.md#并行算法与协程)
- 游戏协程可通过 `caors::events_async` 等待下一次事件，等待完成或取消时自动断开订阅。[等待事件](docs/reference/events.md#在协程中等待下一次事件)
- 新增 `caors::events_execution`，游戏可将指定事件订阅投递到目标执行器。投递被拒绝时可保留原工作项，稍后单独重试。[订阅用法](docs/reference/events.md#在指定执行器处理事件)
- Diagnostics 提供游戏侧累计计数器，支持工作线程并发累加，读取时可区分精确上限与溢出。[计数器用法](docs/reference/diagnostics.md#累计事件次数)
- 三种执行器支持按实例观测工作项，游戏可通过 `caors::execution_diagnostics` 同时接收任务与游戏作用域的计时。执行器布局有变化，宿主和插件须一起重编译。[追踪用法](docs/reference/diagnostics.md#追踪任务和游戏作用域)
- `debug_tracking_resource` 支持在静止期安装分配与释放观察器。游戏可通过 `caors::memory_diagnostics` 把选定资源的事件写入现有日志缓冲。[接入示例](docs/reference/diagnostics.md#把分配事件写入日志)

- 游戏可用 `caors/identity/type_declaration.h` 声明业务类型名和 GUID，无需包含容器或链接 Runtime。[类型声明](docs/reference/traits.md#类型名称与稳定-guid)

- Meta 方法匹配在启用异常时向调用方传播临时分配异常，`method::matches_arguments` 的两个重载已移除 `noexcept`。宿主与插件应一起重编译。[方法参数转换](docs/reference/meta-properties-and-methods.md)

- 异常支持和默认分配对齐可单独包含 `caors/base/config.h`，后台线程和动态库能力可包含 `caors/platform/config.h`。原有的 `caors/config.h` 继续提供全部配置。[平台配置](docs/reference/platform.md)

- `caors::serialization_native` 和 `caors/serialization/native.h` 提供游戏自定义 C++ 类型的注册与存档读写。使用该入口的目标可以关闭 GLM 查找。[原生存档](docs/reference/serialization.md)

- 离线存档工具可通过 `caors::serialization_format` 读写逻辑值，通过 `caors::serialization_schema` 校验契约和迁移字段。[离线消费](docs/reference/serialization.md)

- 游戏可单独请求 `meta` 并链接 `caors::meta` 使用反射，无需查找 GLM。[类型注册](docs/guides/type-registration.md)
- `caors/serialization.h` 移除了数学头的间接包含。使用数学类型的代码应显式包含对应数学头。游戏可以单独请求并链接 `caors::math_serialization`，用一次数学记录注册完成原生数学对象的读档和反射编辑。[数学存档](docs/reference/math.md#冻结计划的具名记录)

- 数学反射由 `caors/registration/math.h`（含 `caors/math/registration.h` 转发入口）迁至 `caors/integration/math_meta.h`。编辑器链接 `caors::math_meta`，改在 `registry_builder` 上调用 `integration::register_math_types` 并冻结；游戏存档从 `serialization/math_records.h` 和 `serialization::register_math_records` 迁至 `caors/integration/math_serialization.h` 和 `integration::register_math_records`，同一代只需登记一次。[数学适配](docs/reference/math.md#反射属性注册)

- Jobs 新增 `job_context::scratch_resource()`。同步节点可借用本线程的 PMR 临时存储，返回时自动回滚。宿主和插件需一起重编译。[节点临时内存](docs/reference/jobs.md#节点临时内存)

- Jobs 的 `ctx.fail()` 只跳过依赖失败节点的后继。独立分支继续，图在收尾后报告 `failed`。需要停止整张图时，由持有 `job_run` 的调用方请求取消。宿主与插件需一起重编译。[Jobs 关闭与失败传播](docs/reference/jobs.md#驱动与关闭)

- Meta 统一了类型登记和扩展的默认名称解析，继续允许注册代为组合类型指定本代名称。原生描述符布局已调整，宿主与插件需一起重编译。[类型名称规则](docs/reference/meta.md#内部结构type_record-和-ops)

- Meta 的 `construction` 可按值复制，并通过副本调用原注册代的构造函数或工厂。句柄布局已调整，宿主与插件需一起重编译。[Meta 参考](docs/reference/meta.md)

- Identity 新增 `string_name::try_intern(text, status)`，连续注册时可保留首个错误。Meta 注册入口已采用该重载。[名称驻留](docs/reference/core.md)

- Data 的文本值改用 `data::value::text()` 构造。无效 UTF-8 在创建值或写入记录字段时返回错误，JSON 与 MessagePack 继续校验读写输入。[迁移说明](docs/guides/upgrade-v0-10.md#构造存档文本)

- Async 的动态协程帧默认使用 CAORS Memory。游戏可在协程签名中声明 `async::frame_resource` 来指定本次任务的帧资源；宿主和插件须一起重编译。[协程帧的内存资源](docs/reference/tasks.md#协程帧的内存资源)

- 手动执行器、串行执行器和线程池默认在预约时按需增加续体席位。普通队列仍有容量上限，显式传入的续体容量（包括零）也是固定上限。执行器布局和构造接口有变化，宿主与插件须一起重编译。[Execution 容量与关闭](docs/reference/tasks.md#execution-手动执行器)

- 同步订阅的 `signal`、`sink`、`connection` 和 `scoped_connection` 从 `caors::core` 迁至 `caors::events`。原 `caors/core/{signal,sink,connection}.h` 改为 `caors/events/` 下的同名头，宿主和插件需一起重编译。可单独链接 `caors::events`。[Events 参考](docs/reference/events.md)

- 普通 C++ 类型的 `type_id` 默认属于本模块的本次加载。插件共享业务类型和自定义能力时，宿主先调用 `identity::declare_shared_type<T>()`，插件在首次查询前调用 `identity::bind_shared_type(key)`。宿主和插件需要一起重编译。[插件接入](docs/guides/plugin-integration.md#共享原生类型)

- Meta 注册表移除 `find_type(const std::type_info&)`。原先调用 `find_type(typeid(T))` 的代码改用 `find_type<T>()`，持有 CAORS 运行期编号时直接调用 `find_type(id)`。依赖动态类型的调用方需传递具体对象的 Meta 视图。宿主和插件需一起重编译。[运行时类型查询](docs/reference/meta.md#type_id)

- GUID、驻留名称和声明身份 traits 归入 `caors::identity`。旧的 `caors/base/guid.h`、`caors/base/string_name.h` 分别改为 `caors/identity/guid.h` 和 `caors/identity/string_name.h`；`caors::guid`、`caors::guid_hash` 和 `caors::string_name` 可继续使用。业务类型的声明特化改在 `caors::identity` 下定义，包含 `caors/identity/type_name.h` 或 `type_guid.h`。宿主和插件需一起重编译。[声明身份示例](docs/reference/traits.md)

- 原生类型编号与编译器类型名从 `caors/base/` 迁至 `caors/identity/`。原 `caors::base::type_id`、`type_id_of`、`compiler_type_name` 改用 `caors::identity` 命名空间，常用的 `caors::type_id` 和 `caors::type_id_of<T>()` 仍可使用。宿主和动态库须一起重编译。[运行时类型编号](docs/reference/meta.md#type_id)

- 分配器、默认 PMR、普通堆和标签的头文件统一平铺在 `caors/memory/` 下。普通堆使用 `caors::memory::heap_allocate/heap_deallocate` 配对分配、释放。基础容器统一包含 `caors/containers/` 下的头文件，类型位于 `caors::containers`。`caors::string` 和 `caors::vector<T, Alloc>` 可继续使用。宿主和插件须一起更新并重编译。[Memory 参考](docs/reference/memory.md)

- 作用域 Arena 与线程暂存迁至 `caors/memory/arena_resource.h`；字节预算从 `core::resource_budget` 迁至 `memory::memory_budget`，公共头为 `caors/memory/memory_budget.h`。原 Core 入口的调用方须更新包含和命名空间，宿主与插件一起重编译。[Memory 参考](docs/reference/memory.md#字节预算)

- Data 的值树、稳定身份序列、构建器、数值转换、路径和补丁统一迁至 `caors/data/` 与 `caors::data`。原 `caors/core/value/*.h` 改为 `caors/data/*.h`，原 `caors/core/identified_sequence.h` 改为 `caors/data/identified_sequence.h`。公共接口含旧类型的宿主、库及插件须一起重编译。[Data 参考](docs/reference/data.md)

- 裸存储句柄从 `caors/core/memory_block.h` 迁至 `caors/memory/memory_block.h`，类型与分配函数迁至 `caors::memory`。`release()` 改为返回含指针、大小、对齐、资源的描述。调用方需更新并与宿主、插件一起重新编译。[裸内存句柄](docs/reference/memory.md#memory_block)

- 新增可独立请求的 `caors::diagnostics` 日志组件，支持按级别惰性格式化、同步接收和宿主主动消费的预分配缓冲。[Diagnostics 日志](docs/reference/diagnostics.md)

- Events 支持宿主按需声明公共事件队列，插件在加载时绑定后沿用原订阅和投递入口。派发器的队列索引已更新，宿主及插件须一起重新编译。[跨插件共享事件](docs/reference/events.md#跨插件共享事件)

- Events 的全量 `update()` 在进入回调前固定本轮全部类型的事件，回调中新入队的事件留到下次更新。可配置总待发条数，用 `try_enqueue` 处理满载或关闭，关闭后可排空或丢弃余项。[事件派发](docs/reference/events.md#dispatcher)

- 自描述 JSON 和 MessagePack 改为逐层读取复合值，修复 Web 默认栈下读回深层记录树失败的问题。[格式预算](docs/reference/serialization.md#离线契约与格式往返)

- Math 新增 `try_perspective`，支持有限远面和正无穷远面。有限透视投影的深度系数可处理近远距离乘积极大或极小的相机。[数学接口](docs/reference/math.md)
- Math 新增受检正交投影 `try_orthographic`，反投影也会拒绝非有限视口尺寸或深度跨度。[数学接口](docs/reference/math.md)
- Math 新增浮点向量与四元数的 `try_normalize`。零输入和非有限分量返回空，有限非零输入按最大绝对分量缩放后求单位方向。[数学接口](docs/reference/math.md)
- CMake 支持按需请求 Base、Platform、Memory、Containers、Identity、Core、Data 和 Math。Math 和聚合入口提供 GLM 编译配置，其余七个组件支持在消费端禁用 GLM 查找。[安装与组件接入](docs/guides/build.md#安装)

- Identity 用 `caors::error` 传递错误。`guid::v4()` 返回 `result<guid>`，`string_name::try_intern(text)` 返回 `result<string_name>`，`string_name::set_limits()` 返回 `error`。显式声明返回类型的调用方需更新签名，宿主和插件应一起重新编译。[GUID](docs/reference/core.md#guid)
- 宿主、插件注册和显式允许驻留的存档恢复共用可调整的名称额度。[名称表](docs/reference/core.md#string_name)
- 新增带结构工作预算的 `data::diff`，超限返回可重试错误。[补丁参考](docs/reference/data.md)

- **Platform 与 Memory** 新增 Windows、Linux 虚拟地址区域及任务内线性 PMR 资源。支持按页提交与回收、显式释放重试；尾页部分失败后仍可使用和析构已有对象。Web 预留返回 `not_supported`。[任务内 arena](docs/reference/memory.md#任务内虚拟-arena) · [虚拟地址区域](docs/reference/platform.md#虚拟地址区域)
- 新增由 Runtime 自动区分容器的 `slot_map<T>`，支持旧句柄校验。固定块池和分级池可用 `trim()` 归还全空 chunk，同时保留活跃对象。[槽位句柄与内存池](docs/reference/memory.md#运行期槽位句柄)
- Core 的字节缓冲冻结时隔离此前借出的可写地址，纯追加写入仍可直接转交长期堆上的分配。缓冲对象布局已更新，宿主与插件须一同重新编译。[字节缓冲](docs/reference/core.md)
- Platform 新增 `secure_random`，可填充任意长度的字节区间，失败返回错误。UUIDv4 与此入口共用系统熵源。[平台参考](docs/reference/platform.md)
- 逻辑值补丁新增 `test_value`，支持修改前按路径校验预期值；失配时拒绝整批操作。[逻辑值补丁](docs/reference/core.md)
- 逻辑映射与存档计划只接受字符串、GUID、有符号或无符号整数作为键。读取含布尔键的存档会失败，布尔条目值仍可正常读写。[序列化参考](docs/reference/serialization.md)

## v0.9.0 — 2026-12-06（alpha 源码）

这是一次破坏性升级。请用同一套新头文件、公共宏、GLM 配置和运行库重新编译宿主与扩展模块。交付范围与已知限制见[版本说明](docs/versions/v0.9.0.md)。

- **Platform** 增加编译目标、架构、编译器、ABI、标准库、指针宽度、字节序探测，以及页大小、进程可用处理器与指令集查询。Windows 跨处理器组计数会报告 `not_supported`。[平台参考](docs/reference/platform.md)
- **Base 与内存** 统一使用标准 PMR，默认资源为 `base::default_resource()`。使用 `type_id_of<T>()` 取得进程内类型身份，持久化使用 GUID；驻留名称的哈希器为 `string_name::hash`。`result<T,E>` 只构造活动分支，原来直接读写字段的调用方需改用结果接口。[内存参考](docs/reference/memory.md)
- **Core** 提供只移动的拥有存储、稳定地址对象、可调用对象、arena、缓冲与字节预算。逻辑数据改用不可变 `core::value`，用 Path/Patch/Diff 编辑和生成差异。同步订阅迁至 Core；依赖延迟投递与主动推进的代码继续使用 Events dispatcher。[Core 参考](docs/reference/core.md)
- **Math** 采用 GLM 1.0.3，默认右手系、零到一深度。矩阵按 `m[col][row]` 访问，四元数按 `{w,x,y,z}` 构造。支持局部 TRS、仿射逆、法线变换、视锥分类和射线求交。数学反射使用具名记录并显式注册。[数学参考](docs/reference/math.md)
- **Meta** 通过显式 builder 冻结注册代。原生拥有值用 `meta::any`，需要复制时显式 clone。读写借用区分 const，属性可绑定实例，方法和模块函数可按名调用，同名签名通过 `overload_set` 枚举。类型化注解用 `metadata().find<T>()` 查询，能力归入 `meta::cap`，关联容器能力名为 `associative`。[反射参考](docs/reference/meta.md)
- **Serialization** 原生对象按冻结 Plan 编解码或恢复；用 `json::encode(value)` / `json::decode(text)` 保存和恢复带身份的逻辑值。MessagePack 同样区分完整值与普通格式。类型级 Codec 和字段级选择、路径诊断、离线 Data Schema 与版本迁移均有独立契约。格式后端拒绝无效 UTF-8，MessagePack 拒绝多余尾部字节。[序列化参考](docs/reference/serialization.md)
- **Execution、Async 与 Jobs** 退役旧 Tasks。手动执行器、线程池、串行执行器支持有界投递和关闭后兑现已预留续体。协程由 runtime 和 scope 管理，支持取消、超时及外部完成；同步 CPU 工作可组成静态依赖图。Web 单线程由宿主主动推进。[迁移对照](docs/reference/tasks.md#从旧-tasks-迁移)
- **Object 与 Plugins** 旧对象管理器、对象域索引、插件清单与插件生命周期编排退出底座。宿主管理对象和 GUID 映射，以显式注册代暴露反射；动态库通过 `platform::shared_library` 加载。关闭执行器、释放对象和回调之后再卸载提供代码的模块。[对象迁移](docs/reference/objects.md) · [插件集成](docs/guides/plugin-integration.md)
- **构建与性能** C++20 及配套标准库为最低要求。Windows x64、Linux x64 与单线程 Web 的工具链组合见[构建指南](docs/guides/build.md#环境要求)。本版接受手写 JSON 四字段记录的检查成本，实测结果见[同机性能对照](benchmarks/results/2026-12-06-windows-msvc-foundation-release.md)。

## v0.8.0 — 2026-11-30（alpha，已发布）

### 破坏性变更

- 移除 resources、assets 及 io 模块和专用示例/消费；宿主负责资源与文件策略。
- 序列化保留内存接口，删除文件/流入口；MessagePack 字节结果使用 serialization 命名空间。
- 插件清单由宿主读取，保留文本解析及平台动态库加载。
- 迁移见[退出指南](docs/guides/application-modules-removal.md)。

### 验证与已知限制

- CI 基准入口迁移到保留的通用基准；压力检查显式拒绝零匹配用例。
- any 复制语义未修改；不可复制值应移动或借用，限制见[值参考](https://github.com/synchronized/caors-core/blob/v0.8.0/docs/reference/meta-values.md#当前-any-的复制限制)。

### 其他

- 工程注册与配置对象状态移入私有实现，保持既有生命周期；修复 `create_owned` 在拥有表扩容失败时新对象未释放的问题。

## v0.7.0 — 2026-10-21（alpha，已发布）

- Emscripten 静态单线程基线：补充共享快照回退、平台能力查询、32 位 GUID 哈希和浮点解析兼容，接入与限制见 [Web 指南](docs/guides/emscripten.md)。
- 修复异步 I/O 终态回调对 std::function 移后状态的依赖，确保通知被丢弃时释放捕获对象并收口分块读取。
- 公共类型布局发生变化，升级时统一重编译库与使用方。64 位 GUID 哈希保持原算法，32 位采用折叠；哈希值不作为持久化标识。

## v0.6.0 — 2026-10-20（alpha，已发布）

- Catch2 与 ctrack 改为锁定归档源码缓存，新增离线、按项并发锁和可配置缓存目录；首次测试/基准配置需要联网或预填缓存，核心构建和父目标复用不获取依赖。

- 修复空参数包实例化的未使用诊断，以及 identity 测试插件以 C linkage 按值返回 C++ 类型的警告。
- 默认将 CAORS 自有目标已启用的编译警告视为错误，可通过 `CAORS_WARNINGS_AS_ERRORS=OFF` 关闭；修复构造函数导出、名称遮蔽及 JSON 控制字符转义诊断，工具链例外见构建指南。

## v0.5.0 — 2026-10-20（alpha，已发布）

- 新增 request_refresh：独立选择新来源，最新刷新意图控制单资源默认绑定发布，旧请求仍可返回自己的对象。
- 修复资源 cache 发布阶段分配失败时索引可能不一致的问题，替换先准备分配再提交。
- 新增串行 read_all_chunked 与 consume_chunks，区分完整结果内存和逐块消费背压；不隐式关闭共享文件。
- 新增来源快照成本基准，同次捕获内共享 source 冻结根；不跨次复用快照。cache/request 布局改变，升级需统一重编译宿主与插件。测量和优化状态见 [v0.5.0](docs/versions/v0.5.0.md)。

## v0.4.0 — 2026-10-20（alpha，已发布）

- resolver/mount 新增拥有式挂载、不可变并发路由及嵌套快照，旧快照在 unmount/remount 后保留来源；原同步借用接口保留。
- 新增拥有式异步文件、精确范围读取、明确预算、取消/完成通知/关闭协议；原生可选能力默认 unsupported，显式 worker 适配无整文件回退，不引入 libuv 依赖。
- provider/source 向使用 `context.sources` 的 loader 传递同次加载来源快照，依赖预加载共用来源，同 GUID 继续复用首次操作；配置工厂提供拥有式后端和循环检查。
- 新增异步 VFS 端到端示例；公共虚表与状态布局变化，升级须统一重编译库、宿主与插件。验收与发布状态见 [v0.4.0](docs/versions/v0.4.0.md)。

## v0.3.0 — 2026-10-19（alpha，已发布）

- 新增 async_loader、拥有型进度与 move-only 完成凭证，接入现有共享请求、独立取消和协程；支持宿主延迟 I/O，不引入 libuv 依赖。
- 原同步 loader 源码保持兼容；虚函数表及相关状态布局变化，升级时须同时重编译库、宿主与插件，不能混用旧二进制。
- asset_manager 可初始化默认 worker/completion，asset_group 复用特殊调度；实际操作清理前拒绝 runtime 重配，旧 group 在重配后失效。

- CMake preset 默认动态库；静态库使用 `*-static-debug/release`，旧 `*-shared-*` 名称移除，原无前缀静态调用需迁移。
- 常规 CI 精简为 Linux 5 组、Windows 3 组，补充 Windows workflow；Debug 等组合保留按需验证。

## v0.2.0 — 2026-10-19（候选，尚未发布）

### 修复

- 修复目标线程提前完成调度时，协程可能在调用线程继续执行的竞态，保证成功切换的恢复线程。

### 调度后端

- 删除 Asio 依赖；内置线程池使用标准库线程和条件变量，execution_context 使用调用线程驱动的任务队列。
- 协程入口从 `caors/tasks/asio.h` 改名为 `caors/tasks/coroutine.h`，调用方需更新 include。

### 宿主集成

- 新增外部 executor 拥有型适配；宿主关闭并丢弃队列任务时，关联请求进入明确失败终态。
- 同一资源的独立加载/重载调用共享底层工作，取消订阅互不影响；需要旧的全局取消行为时改用 `cancel_shared()`。
- 增加 runtime 身份、跨模块创建/释放、显式模块 pin 与 allocator/弱引用寿命的验证和契约说明。

### 工程

- 支持 `CAORS_LIBRARY_TYPE=AUTO/STATIC/SHARED`、按需测试/benchmark 依赖及外部依赖版本检查。
- 日志选项改用 `CAORS_` 前缀，旧选项仅作默认值，新值优先；子项目默认关闭自身测试。
- 静态库默认 PIC，动态库隐藏内部符号；SONAME 和安装包兼容匹配按 major.minor 划分。

- 工程版本集中到 `cmake/caors_version.cmake`，生成头、运行时查询和安装包版本继续由同一来源派生。
- 项目私有 CMake 模块与辅助函数统一使用 `caors_` 前缀；直接包含旧脚本的调用需改用新文件名。
- 增加父工程集成测试，检查函数名称隔离、警告选项作用域和版本生成一致性。

### 文档

- 建立文档职责、物理目录、权威来源和命名规范。
- 补充开发、CI、版本准备、发布验收和发布后复核流程及模板。
