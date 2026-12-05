<!-- 序列化格式入口迁入 `serialization::json` 和 `serialization::messagepack`。原生对象用 `encode(plan, object)`、`restore_into(plan, target, input)`；完整 Value 往返用 `encode(value)`、`decode(input)`。原 `encode_messagepack(value)` 须迁为 `messagepack::encode_plain(value)` 以保留标准 MessagePack 字节。原 `json_reader` 改为 `json::field_reader`。使用旧入口的宿主和插件须更新源码并重新编译。[格式接口](docs/reference/serialization.md#api-速查)
- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 变更记录

本文件记录面向使用者的变化。未发布内容进入 Unreleased，发布准备时移入带版本和日期的章节。
本次建立变更记录，不追补未经核实的历史版本；工程版本不等同于已经发布。
准备与发布步骤见[发布流程](docs/guides/release.md)。

## Unreleased

- Platform 新增编译目标、工具链、ABI 和标准库探测，以及页大小、可用逻辑处理器和基础 CPU 指令集查询。[接口与失败行为](docs/reference/platform.md)

- 退役 `caors/tasks.h` 和 `caors/tasks/*`。有界投递迁至 Execution，协程结果、取消与完成通知迁至 Async。旧宿主须更新源码并重新编译。[迁移对照](docs/reference/tasks.md#从旧-tasks-迁移)

- 新增 `execution::serial_executor`，可在已有线程池或手动执行器上按顺序执行回调，支持有界重试和关闭后兑现预留续体。使用先前开发版 Execution 头文件的消费者须重新编译。[串行执行器](docs/reference/tasks.md#execution-串行执行器)

- 新增 `execution::thread_pool`，支持有界投递、关闭后兑现预留续体和池外 `join()`。与手动执行器共用队列实现，使用旧开发版头文件编译的消费者须重新编译。[线程池接口](docs/reference/tasks.md#execution-线程池)

- 新增有界手动执行器。队列满时保留任务供调用方重试，预留的续体在关闭后仍可入队。[Execution 手动执行器](docs/reference/tasks.md#execution-手动执行器)

- 删除 `caors/meta/value/fwd.h`。使用 `meta::any` 时包含 `caors/meta/value/any.h`；只需声明借用类型时包含 `caors/meta/value/any_ref_fwd.h`。

- Math 集中提供基础类型头、六方向常量和四元数插值。投影默认右手系与零到一深度，几何头可按类型包含，二阶矩阵与三角形支持具名记录。反射适配入口为 `caors/registration/math.h`，原包含路径仍可使用。[Math 参考](docs/reference/math.md)

- 透视投影支持将远裁剪距离设为正无穷，涵盖左右手系与两种裁剪深度范围。[变换和投影](docs/reference/math.md#变换和投影)

- 新增射线与 AABB、双面三角形的求交，共用 `ray_hit::t` 表达原始射线上的命中位置。[射线求交](docs/reference/math.md#射线求交)

- 新增 `math::classify(frustum, box)`，区分可剔除、可能相交和完全在视锥内的包围盒。现有 `intersects()` 复用该分类。[包围盒](docs/reference/math.md#包围盒)

- 数学包围盒新增显式空盒与 `transform_aabb()`，支持从含负缩放或剪切的世界矩阵计算轴对齐包围盒。[包围盒](docs/reference/math.md#包围盒)

- 新增 `math::try_decompose_trs()`，可从矩阵恢复包含负缩放的局部变换，剪切超出容差时返回空。[变换和投影](docs/reference/math.md#变换和投影)

- 新增 `math::try_inverse_affine()` 和 `math::try_transform_normal()`，支持包含非均匀缩放、反射和剪切的仿射变换。[变换和投影](docs/reference/math.md#变换和投影)

- 新增局部变换值类型 `caors::transform` 和矩阵转换函数 `math::to_matrix()`。三个分量支持反射编辑及 JSON、MessagePack 往返。[变换和投影](docs/reference/math.md#变换和投影)

- 方阵已迁至 GLM，提供 `caors::mat2/3/4` 和双精度别名。下游须重新编译，将旧下标 `m(row, col)` 改为 `m[col][row]`，零矩阵和单位矩阵分别用 `{0}` 和 `{1}` 显式构造。不同精度参与普通矩阵运算时先显式转换。原有数学记录的 GUID 和 `columns` 字段沿用原格式。[矩阵与变换](docs/reference/math.md#使用示例)

- 四元数迁为 GLM 原生类型。下游需重新编译，并将旧的四分量构造 `{x, y, z, w}` 调整为 `{w, x, y, z}`。单位旋转使用 `caors::quat{1, 0, 0, 0}`，轴角使用 `glm::angleAxis(radians, unit_axis)`。已有具名记录沿用原 GUID 和字段名。[四元数用法](docs/reference/math.md#使用示例)

- 二至四维向量已迁为 GLM 原生类型，新增根命名空间别名，如 `caors::vec3`。原 `caors::math::vec3` 等名称仍可使用。升级时重新编译库和下游，将向量的 `zero()/one()` 改为显式标量构造，混合精度运算先转换操作数。数学记录保留原 GUID 和分量字段名。[向量类型](docs/reference/math.md#当前类型和模板别名)

- 数学库接入固定版本的 GLM。链接 `caors::caors` 会传递 GLM 头文件和零到一的投影深度配置。首次离线构建需预填 GLM 缓存或提供匹配的父工程目标。[数学配置](docs/reference/math.md#头文件)

- 新增 `core::resource_budget`，并发任务可按字节申请额度，持有凭证期间计入预算，析构时自动归还。[字节预算](docs/reference/core.md#字节预算)

- 裸内存句柄 `memory_block`、`allocate_block()` 和 `try_allocate_block()` 移至 `caors::core`。原来通过 `caors::` 或 `caors::memory::` 使用它们的调用方须包含 `caors/core/memory_block.h`、更新命名空间，并使用同版库重新编译。[裸内存句柄](docs/reference/memory.md#memory_block)

- 临时内存统一使用 `caors/core/arena_resource.h` 中的 `core::arena_resource`、`core::arena_scope` 和 `core::thread_scratch()`。原 `stack_resource`、`monotonic_resource` 的 `reset()` 若用于归还内存，请改用 `release()`。新 `reset()` 与作用域回滚均保留容量，包括大块。旧 `trim()` 调用若需归还缓存，可用 `release()` 归还全部自有块。[Core Arena](docs/reference/memory.md#core-arena)

- 默认 PMR 资源统一为 `caors::base::default_resource()`（头文件 `caors/base/memory_resource.h`）。原 `get_system_memory_resource()`、`process_resource()` 和 `library_resource()` 改用该引用，原 `get_default_memory_resource()` 改取该引用的地址。调用旧导出函数的宿主和模块须重新编译。[内存资源](docs/reference/memory.md#固定默认资源与迁移)

- 同步订阅接口由 `caors::core` 提供。使用旧 Events 别名的调用方须将命名空间改为 `caors::core`，包含对应的 `caors/core/{delegate,signal,sink,connection}.h`。`scoped_connection` 与 `connection` 共用头文件。`caors::events::dispatcher` 仍可通过 `caors/events.h` 使用。[同步订阅与事件派发](docs/reference/events.md#命名空间和头文件)

- 反射支持直接按名调用本地成员方法和模块函数，可写 `type.invoke(name, host, args...)` 或 `module.invoke(name, args...)`。宿主与注册模块须使用同版头文件和库重新编译。[方法调用](docs/reference/meta-properties-and-methods.md)

- 反射的同名重载集合从 `meta::method_set` 更名为 `meta::overload_set`。显式声明使用新类型名；按名查找仍用 `find_method(name)`，选定的单个重载仍是 `meta::method`。宿主与注册模块须使用同一版头文件和库重新编译。[方法反射](docs/reference/meta-properties-and-methods.md)

- Meta 方法记录移除了重复的内存资源指针。升级共享库时，请用同一版头文件重新编译登记反射方法的宿主和模块。

- 方法组通过 `overloads()` 遍历；构造、调用实参和调用结果的头文件分别为 `caors/meta/construction.h`、`caors/meta/call/argument.h` 和 `caors/meta/call/invoke_result.h`。构造和方法共用 `parameter_descriptor` 和 `parameter_mode`。序列元素位置通过能力视图的 `at(index)` 取得。[反射接口](docs/reference/meta-properties-and-methods.md)

- `meta::method` 新增 `parameters()` 和 `return_kind()`，可在调用前查询参数的传递方式和声明的返回形式。[方法反射](docs/reference/meta-properties-and-methods.md)
- 原生借用统一由 `meta::make_any_ref(object)` 或 `meta::make_any_ref(type, object)` 创建。可写借用用 `data()` 取地址，只读借用的类型为 `const_any_ref`。读取混合权限的 tuple 元素可用 `view.as_const().at(i)`。[Meta 借用](docs/reference/meta-values.md#any_ref)
- `meta::any::ref()` 迁为 `borrow()` 或 `borrow_const()`。对拥有者的 `try_get<T>()` 迁为 `try_cast<const T>()`，`try_get_mutable<T>()` 迁为 `try_cast<T>()`。原 `meta::any::mutable_data()` 迁为 `data()`，其返回指针随拥有者的 const 性区分读写。获取借用或原生指针时须持有左值拥有者。[Meta 值与运行期视图](docs/reference/meta-values.md#拥有原生对象)
- 反射构造签名从 `meta::native_construction` 更名为 `meta::construction`。显式引用该类型的调用方需更新类型名并重新编译。[构造与工厂](docs/reference/meta.md#构造与工厂)
- 退役反射的 wrapper traits、间接类型和可空性查询；属性通过原生类型及具体能力查询。普通 Record 授权由序列化层检查，指针和借用字段需选择合适的持久化策略。[序列化](docs/reference/serialization.md)
- 删除 `meta::context`、`default_context()` 和顶层 `caors::runtime`、`caors::runtime_options`。原 `runtime.get_meta_registry()` 调用方直接持有 `meta::registry`，通过 `meta::registry_options` 配置资源。类型注册、Math 注册和已注册类型查询均须传入目标注册表。宿主和注册模块须使用同版头文件重新编译。[显式注册表](docs/reference/meta.md#显式注册表)

- 嵌套类型改用 `type::nested_types()` 遍历。原 `nested_count()` 对应范围的 `size()`，原 `nested_name_at(i)` 和 `nested_at(i)` 分别对应 `at(i).name` 和 `at(i).type`。[嵌套类型](docs/reference/meta.md)

- 模块查询句柄 `meta::module_view` 更名为 `meta::module`。显式使用旧类型名的调用方须更新名称，宿主和注册模块须使用同版库重新编译。[模块查询](docs/reference/meta.md#metamodule)

- 类型与模块的成员枚举统一为 `properties()` 和 `methods()`。原 `*_count()` 改用范围的 `size()`，原 `*_at(i)` 改用 `at(i)`。继承方法查询和调用使用冻结的声明及基类路径索引。宿主与注册模块须一起重新编译。[成员枚举](docs/reference/meta-properties-and-methods.md)

- 反射方法改用静态签名和具名操作表。宿主和提供方法注册的模块须用同版头文件重新编译。启用自定义实参转换时，重载匹配只查询支持的目标类型，实际转换在选定方法后执行。[方法调用](docs/reference/meta-properties-and-methods.md)

- 属性声明改用具名操作表，模块全局属性和两种注册入口共享这套内部协议。注册模块和宿主须使用同版头文件重新编译。冻结会检查继承属性重名，可写引用 getter 可显式登记 `meta::allow_mutable_borrow`。[属性位置](docs/reference/meta-values.md)

- 实例属性的位置改由 `property.bind(host)` 定位。曾使用独立属性绑定的调用方改为包含 `caors/meta/property.h`，保存 `meta::property` 即可重复绑定实例。原生属性路径现在也可以按名访问继承字段。[反射值与位置](docs/reference/meta-values.md)

- 基础容器统一在 Base，每种容器有同名公共头，聚合入口为 `caors/base/containers.h`。原 `caors/core/containers.h` 的使用方改用 Base 头；`hash_map/hash_set` 改用 `base::unordered_map/unordered_set`，按默认反射名称查询时，前缀也从 `caors.hash_map`、`caors.hash_set` 改为 `caors.unordered_map`、`caors.unordered_set`。字符串可用 `base::make_string(resource)` 创建，其余容器通过构造函数选取资源。[基础容器用法](docs/reference/core.md#基础容器)

- 移除 `caors/meta/property_constraints.h` 及其范围、默认值、必填、非空和候选值注册函数。原 `property.schema()` 的调用方可登记编辑器或配置模块自有的属性注解，并通过 `property.metadata().find<T>()` 查询；存档字段必填继续使用 `serialization::field::required`。[属性注解迁移](docs/reference/meta.md#属性约束)

- 反射元数据统一按注解类型登记和查询。原 `metadata("category", value)` 可迁为 `metadata(category{value})`，读取使用 `metadata().find<category>()`。同一目标重复登记同一注解类型会报错。原 `caors/meta/metadata.h`、`metadata_map` 和按名查询已退役，宿主与共享库须同步重编译。[反射参考](docs/reference/meta.md#metadata)

- 退役 `caors/base/type_id_debug.h` 及编号反查、名称查询和快照接口。已知 C++ 类型时可包含 `caors/base/compiler_type_name.h`，使用 `caors::base::compiler_type_name<T>()` 取得保留 cv/ref 的编译器拼写。使用旧诊断符号的调用方须迁移并重新编译。[反射参考](docs/reference/meta.md)

- 精简 `meta::cap` 公共名称。协议约束、绑定和适配模型分别使用 `contract`、`binding` 和 `model`。外部 Facade 和 View 改用 `facade_base.h`、`view_base.h` 及其同名基类。协议描述使用 `contract_traits`、`contract_info` 和 `contract_info_of`，Proxy 构建器使用 `proxy::builder`。更新外部特化及引用后，宿主和共享库须同步重编译。[反射参考](docs/reference/meta.md#自定义-capability)

- 反射能力与原生类型统一使用 `type_id`。原 `capability_id`、`capability_key` 迁为 `type_id`，查询协议使用 `meta::cap::contract_id<C>()`，头文件为 `caors/meta/cap/contract.h`。宿主和共享库须同步重编译。[反射参考](docs/reference/meta.md)

- 可为只有组合名称的容器或指针指定本代注册名。例如同一个 `std::vector<int>` 可以在游戏和编辑器注册代分别命名。[反射参考](docs/reference/meta.md)

- 反射类型视图拆分原生描述和注册代记录。原 `type.registered()` 迁到 `registry.resolve(type.id())`，原 `type_kind` 及属性上的容器分类、元素和键值查询迁到 `type.capability<C>()`，包装目标用 `type.wrapped_type()`。视图布局已改变，宿主及共享库须同步重编译。[反射参考](docs/reference/meta.md)

- 类型名称和稳定 GUID 改为独立声明。将 `core::type_name<T>::value` 或 `core::type_identity<T>::name()` 迁移到 `core::type_name_traits<T>::value`，将 `core::type_identity<T>::guid()` 迁移到 `core::type_guid_traits<T>::value`。原 `core::has_type_name_v<T>` 的调用方可改用 `!core::declared_type_name<T>().empty()`。[定制示例](docs/reference/traits.md#类型名称与稳定-guid)

- 原生值操作拆为 `core::storage_ops` 和 `meta::native_type_ops`，移除 `meta::value_storage_ops` 和 `caors/meta/value_ops.h`。复制构造通过 `type.storage_ops()` 查询，原生值初始化和赋值通过 `type.native_ops()` 查询。Any 使用 Core 的小对象存储与 PMR 堆存储，宿主及共享库须同步重编译。[反射参考](docs/reference/meta.md)

- 退役 `meta::cap::wrapper_access<T>`、`wrapper_set_context` 和内部 wrapper 操作表。自定义包装类型可继续通过 `wrapper_traits<T>` 提供反射描述，需要保存的字段通过显式策略接入序列化。宿主和共享库须同步重新编译。[迁移说明](docs/reference/traits.md#对象引用适配)

- 外部反射能力改用目标注册代显式登记的 `meta::cap::binding<C>`。旧静态能力列表、按裸函数表登记及查询的入口已退役。Proxy 包含 `caors/meta/cap/proxy.h`，用 `C::model<T>::make()` 生成绑定；原生值的布局与生命周期操作改用 `type.storage_ops()`。能力身份与稳定描述迁到 `meta::cap`，宿主及共享库须同步重编译。[反射能力](docs/reference/meta.md#自定义-capability)

- 移除六个转发头。已有源码请更新 `#include` 路径。

  | 已退役 | 替代入口 |
  | --- | --- |
  | `caors/error.h` | `caors/base/error.h` |
  | `caors/result.h` | `caors/base/result.h` |
  | `caors/meta/value/any_storage.h` | `caors/meta/value/any.h` |
  | `caors/meta/value/any_value.h` | `caors/meta/value/any_ref.h` |
  | `caors/meta/detail/type_identity.h` | `caors/base/type_id.h` |
  | `caors/tasks/inline_executor.h` | `caors/tasks/executor.h` |

- 移除 `get_capability<T>()` 和配套的 `type.has_capability<T>()`。协议通过 `type.capability<C>()` 或 `ref.capability<C>()` 查询，描述数据通过 `type.metadata().find<T>()` 查询。Proxy 写入须显式请求读写视图；使用旧接口的宿主与插件需要同步迁移并重新编译。[反射参考](docs/reference/meta.md)

- 移除 `meta/capability_facade.h` 和 `meta/capability_bind.h`。使用旧基类的自定义扩展需改为登记 `meta::cap::binding<C>`，通过 `type.capability<C>()` 或 `ref.capability<C>()` 查询，并重新编译。[反射能力参考](docs/reference/meta.md)

- 新增 `plan::scan_references`。编辑器可从存档读取显式领域引用、目标类型和位置。Codec 可用 `references()` 声明无对象引用，或指定由子计划扫描的字段。标准路径和时间 Codec 已声明无引用。宿主与提供 Codec 的插件须一起重编译。[引用扫描](docs/reference/serialization.md#扫描存档中的对象引用)

- 移除 `type_guid` 和 `caors/base/type_guid.h`。类型声明、注册、查询直接使用 `caors::guid`，原先的 `type.guid().value` 改为 `type.guid()`。宿主与插件须一起重编译，存档中的 GUID 文本和字节编码兼容。[GUID](docs/reference/core.md#guid)

- 离线契约统一使用 `data_schema`。使用 `plan.export_schema()` 导出，用 `record_migration::build(snapshots, revisions)` 编译相邻修订。旧记录契约类型、转换和导出入口已移除。[离线契约与格式往返](docs/reference/serialization.md#离线契约与格式往返)
- 自定义 Codec 可声明具名字段的子类型并通过冻结计划读写。字段的实际类型可在写入时由借用对象决定，在恢复时由稳定 GUID 从预声明的候选中选择。原生恢复保留格式后端报告的输入字节偏移。[序列化参考](docs/reference/serialization.md#plan-中的自定义-codec)
- 移除 `field_options` 的两个版本字段和 `format_features::schema_required`。移除 `field_value_reader`、字段 Reader 多态虚函数、`text_writer` 和 `write_value_to(field_writer&, value)`。自定义后端及插件须重新编译。移除手动拆取多态封装的接口，独占对象通过冻结计划自动恢复，普通逻辑值可按契约写 JSON，也可用 `encode_messagepack` 写 MessagePack。[序列化参考](docs/reference/serialization.md)

- 移除 `serialization/config_validation.h`、`validate_config`、`apply_config_defaults` 及其诊断结果类型。原调用方可通过属性元数据读取约束和默认值，在业务层执行检查或初始化。[配置的业务约束](docs/reference/serialization.md#配置的业务约束)

- 兼容字段 Reader 的多态接口改为直接接收 `polymorphic_options`。移除 `serialization::context` 和 `serialization/external_ref.h`。外部引用由宿主按持久化的 GUID 解析，Plan 通过执行选项接收内存资源。自定义字段 Reader 需要更新覆盖函数并重新编译。[序列化参考](docs/reference/serialization.md#api-速查)

- 移除旧静态 Codec 的 `codec_traits<T>`、`codec_of<T>()`、`find_codec(type)`、字段回调表和视图。自定义 Codec 通过 `serialization::cap::codec::of<T, Codec>()` 登记，版本相关的行为随注册代冻结。旧上下文中的 Codec 版本、借用存储和解码前置条件一并移除。使用旧接口的宿主与插件需要迁移并重新编译。[自定义 Codec](docs/reference/serialization.md#plan-中的自定义-codec)

- 移除字符串和 GUID 的五个内建 `codec_traits` 特化。拥有型字符串和 GUID 使用冻结 Plan 读写，`std::string_view` 可显式登记只写快照 Codec。[序列化参考](docs/reference/serialization.md#serialization-codec)

- 移除 `serialization::context` 的旧构造回调、递归深度状态以及仅供旧写出端使用的调试类型名选项。原生记录的工厂改用 `factory_binding`，执行深度改用 `execution_options::max_depth`。使用兼容上下文的宿主和插件须一起重新编译。[序列化参考](docs/reference/serialization.md#api-速查)

- 移除注册构建器的 `.meta()`、`.serialization()` 分段和 `schema_query.h`。属性与方法直接登记，记录策略和字段选项分别通过类型、属性的 `metadata().find<T>()` 查询。使用旧入口的调用方须迁移并重新编译。[类型注册](docs/guides/type-registration.md)
- 退役旧原生字段递归读写和 `serialization::positional_codec()`。pair 和 tuple 通过冻结 Plan 显式登记具名记录、表达类型或业务 Codec。使用旧入口的调用方须更新注册并重新编译。[元组的持久化](docs/reference/serialization.md#元组的持久化)

- 类型化序列化 Codec 可通过 `construct(input, result_resource)` 把结果内存资源传给业务工厂，原有单参数构造签名继续可用。[自定义 Codec](docs/reference/serialization.md#plan-中的自定义-codec)

- 原生对象与不可变值之间改用 `plan.capture(ref)` 和 `plan.restore_into(ref, value)`。移除了全部 `to_value` 和 `read_value_from` 重载，包括显式传入旧上下文的入口。冻结记录可采集只读对象，并能读写已登记基类的实例属性。使用旧二进制的宿主和插件需重新编译。[序列化参考](docs/reference/serialization.md)

- 冻结 Plan 移除了 `execution_options::string_view_storage` 和 `allow_caller_buffer_write`。借用文本与序列可以通过显式登记的只写 Codec 保存快照，读取使用拥有型存储。[借用视图快照](docs/reference/serialization.md#借用视图快照)

- 冻结 Plan 的 `serialization::writer` 直接接收逻辑事件，JSON、MessagePack 和不可变值共用读写协议。`reader_node` 可以重复访问同一字段，格式 Reader 拥有解析结果。记录和字段元数据改为从类型或属性查询，数学类型使用具名记录。旧字段后端使用 `field_reader` 和 `field_writer`，自定义后端及插件需重新编译。[序列化参考](docs/reference/serialization.md)

- 移除原生对象的 `serialize` 和 `deserialize` 重载，含显式传入 `context` 的版本。自定义逻辑后端通过 `plan.write(writer, root)` 写出，通过 `plan.restore_into(root, reader.root())` 读回。原生 GUID 在冻结契约中使用逻辑 GUID。[配置读写](docs/reference/serialization.md#用冻结-plan-读写普通配置)

- 普通 JSON 配置改用 `json::encode(plan, object)` 和 `json::restore_into(plan, object, text)`。移除无 Plan 的 JSON 重载及 `write_json_to`。直接写出的配置根可将 `json::writer` 绑定到调用方缓冲区并设置缩进。独立解析 JSON 继续使用 `json::parse(text)`。[配置读写](docs/reference/serialization.md#用冻结-plan-读写普通配置)

- MessagePack 原生读写统一使用 `messagepack::encode(plan, object)` 和 `messagepack::restore_into(plan, object, bytes)`。移除旧 context 的缺失与未知字段策略。原地恢复保留未提供的非必需字段；离线工具可直接编辑不可变文档以保留未知字段。JSON 默认拒绝重复名称。使用旧公共接口的模块需一起重编译。[字段与格式迁移](docs/reference/serialization.md#用冻结-plan-读写普通配置)

- 删除字段注册的 `legacy_serialized_name` 和 `legacy_field_id`。宿主和后端需一起重编译。需跨版本加载的资产应随版本保存冻结 Plan 的契约快照，字段改名由相邻版本修订处理。[资产迁移](docs/reference/serialization.md#离线契约与格式往返)

- 自定义序列化后端需更新对象入口并与宿主一起重编译。Writer 覆写 `begin_object()`，Reader 覆写 `begin_object(std::size_t field_count_hint)`；字段名等信息继续由 `begin_field` 提供。[后端接口](docs/reference/serialization.md)

- 退役 `find_metadata` 和 `serialization::schema_capability`。命名元数据改用 `metadata().find(key)`；按 C++ 类型查询继续使用 `metadata().find<T>()`。类型和字段策略使用类型化元数据查询。[Meta 查询](docs/reference/meta.md) · [Schema 注册](docs/reference/serialization.md#高级用法序列化-schema-注册)

- 冻结计划的 JSON 和 MessagePack 读写现在可直接接收原生对象。已有同代反射借用的调用方式仍然有效。[用冻结计划读写配置](docs/reference/serialization.md#用冻结-plan-读写普通配置)

- 退役可变 `meta::variant`、按数字字段 ID 编辑 DOM 和 `schema_migration_ops`。普通格式解析及 `plan.capture` 返回 `core::value`，按名称用 `find_field` 查询。旧存档可按历史 Schema 解码再迁移。[迁移说明](docs/reference/serialization.md#读取不可变值)

- 命名元数据、属性默认值和传统 Codec 的 `make_value` 改用不可变的 `core::value`。自定义多态 Reader 通过载荷接口读取，原先重写 `current_variant()` 的后端需要迁移。宿主及插件需一起重编译。[接口迁移](docs/reference/serialization.md)

- 容器批量读写由所选能力绑定提供，多能力类型可以为不同视图提供各自的恢复操作。能力绑定布局已变更，宿主、共享库和插件须一同重新编译。[Meta 参考](docs/reference/meta.md)

- 冻结 Plan 可用普通 JSON 和 MessagePack 保存多态对象、身份序列、关联容器及自定义 Codec。离线工具可用 `plan.export_schema()` 保存资产契约，读取旧配置，按版本链同步升级字段和持久化路径。新增自描述 MessagePack v1，保留整数符号、浮点宽度、序列身份和分支标记。[格式与迁移](docs/reference/serialization.md#离线契约与格式往返)

- 移除 `meta::instance` 和 `meta::view`、`meta::view_const`。用 `meta::make_any_ref` 借用宿主，通过 `host.get_type()` 查询属性或方法，再将宿主传给描述符。只读属性借用返回 `meta::const_any_ref`。更换接口后需重新编译。[宿主借用示例](docs/reference/meta-values.md#any_ref)

- 冻结计划的自定义 Codec 由 metadata 改为能力登记，调用方改用 `.capability(serialization::cap::codec::of<T, C>())`。多能力类型可用 `use_capability<C>` 固定存档策略；使用原生表达转换的类型须显式选择 `representation`。[选择规则与迁移](docs/reference/serialization.md#plan-如何选择持久化策略)

- 删除自动生成默认工厂的 `registration::type_builder<T>::factory()`。反射无参构造改用 `.constructor<>()`，并按 `construction_source::constructor` 查找；依赖独立分配和配对销毁的调用方应显式登记 `.factory(construct, destroy)`。[构造与工厂](docs/reference/meta.md#构造与工厂)
- 退役 `type.create(...)`、`type.create_value()` 与按参数数量推断的 `constructible()`。原生值初始化使用 `meta::any::default_construct(type)`；登记的构造或工厂先用 `type.find_construction(source, args)` 选择，再用签名的 `invoke(type, args, resource)` 调用。工厂可返回具体错误。[构造与工厂](docs/reference/meta.md#构造与工厂)

- 标量查询统一使用 `meta::cap::scalar`。原先读取标量 raw ops 的调用方可通过 facade 查询分类、通过绑定视图读写规范值。[反射参考](docs/reference/meta.md)

- 反射代码通过 `meta::make_pair_view(ref)` 与 `meta::make_tuple_view(ref)` 访问元素。使用旧 pair、tuple facade 或公开操作表的调用方需迁移并重编译。[值视图](docs/reference/meta-values.md)


- 新增独立注册代的原生记录计划，支持采集、默认或显式构造、工厂绑定、就地恢复、整值替换和 `caors.value` v1 自描述 JSON 读写。开发版调用方通过 `plans.find(type)` 取得根计划，按需登记操作。属性可显式设置必需字段和 setter。[原生记录迁移与用法](docs/reference/serialization.md#从原生记录采集不可变值)

- 冻结计划可采集、构造和恢复向量、定长数组、唯一键映射和集合；固定长度和元素结构在写入前预检，容器恢复保留目标分配器，映射与集合按目标等价关系拒绝冲突键。[序列化参考](docs/reference/serialization.md#从原生记录采集不可变值)

- 键值映射能力由 `cap::map` 改名为 `cap::associative`。公共头改为 `caors/meta/cap/associative.h`，自定义适配改为特化 `cap::associative_traits<T>`。集合使用 `cap::set`。标准容器保留范围 for，Map 条目可用结构化绑定分别读取键和值。使用旧视图、迭代器和 raw ops 的调用方需迁移并重编译。[反射容器视图](docs/reference/meta-properties-and-methods.md)
- Variant 的候选查询和分支切换统一使用 `cap::variant`。使用旧视图或 raw ops 的调用方需迁移并重编译。传统序列化保留 `[index, value]` 格式。[分支值](docs/reference/meta.md#分支值)
- 传统 JSON 和 DOM 读取器在空 `std::optional<T>` 的载荷解码成功后才安装候选。空宿主需要可移动或可复制的元素，已持有的可写元素支持就地更新。[指针与包装类型](docs/reference/serialization.md)
- 传统枚举序列化保留整数格式。读入非作用域枚举时仅接受该绑定已登记的值。[枚举读写规则](docs/reference/serialization.md)
- 枚举项支持类型化 metadata 和逐别名查询。使用旧 `enum_capability`、`enum_view`、`enum_value` 或 raw ops 的调用方需迁移至 `cap::enumeration` 并重编译。[迁移示例](docs/reference/meta.md#枚举项的类型化-metadata)

- 顺序容器统一通过 `type.capability<meta::cap::sequence>()` 和 `ref.capability<meta::cap::sequence>()` 查询。原先使用 `meta::sequence_view` 或 `meta::sequence_capability` 的调用方需迁移并重编译。新增按下标重新定位的序列元素位置，冻结注册代中的元素借用保留本代类型，支持只读 span。[Meta 值位置](docs/reference/meta-values.md#定位与修改冻结注册代中的值)

- MessagePack 输出改用只移动的 `core::byte_buffer`。读取方可借用 `view()`，需要长期共享的结果可冻结或显式复制。Core 还新增独立于反射的不可变 `value`、路径读取和替换，以及批量补丁、撤销和差异生成。新增记录、序列、映射构建器和显式精确数值转换。[字节缓冲与不可变值](docs/reference/core.md#字节缓冲和不可变值)

- Core 新增只移动的 `unique_function`，任务回调可使用内联存储。同步信号默认拥有监听者；原来要求修改同一个函数对象的代码请显式绑定 `delegate`。连接句柄可晚于信号销毁。使用任务或信号的宿主与动态库须一起重编译。[信号迁移](docs/reference/events.md#signal)

- `caors::allocator<T>` 和旧 Core 容器统一到 Base。普通复制构造选择固定默认资源，移动赋值保留目标资源。若要让新容器借用指定资源，请在构造时传入分配器。Base 与 Core 字符串的反射名统一为 `caors.string`，使用开发版名称 `caors.base.string` 的代码需更新。宿主和动态库须一起重编译。[容器迁移说明](docs/reference/memory.md#基础容器适配)

- `caors::memory_resource` 现为标准 PMR 的别名。宿主与动态库须一起重编译。移除两种资源适配器、`caors/memory/pmr.h` 和通用裸指针 `try_allocate()`，旧资源获取入口使用 Base 标签 0。注册表、容器及裸内存块可直接借用标准 PMR。[迁移说明](docs/reference/memory.md#标准-pmr-迁移)

- 移除 `set_default_memory_resource()` 和诊断构建选项 `CAORS_INTERNAL_ALLOCATIONS_USE_DEFAULT_RESOURCE`。旧内存接口未指定资源时固定使用系统资源。原先全局安装跟踪资源的代码请改为在 registry、JSON DOM 或容器构造时注入。[迁移示例](docs/reference/memory.md#固定默认资源与迁移)

- Base 新增 SHA-256 内容摘要及标准单调、系统时钟入口。系统时间点继续按 Unix epoch 毫秒保存，超出本机时钟范围的输入会返回错误。[内容摘要与时钟](docs/reference/core.md#内容摘要)

- Base 新增 `CAORS_ASSERT`、`CAORS_VERIFY` 和 `CAORS_FATAL`。需要在 Release 中执行的检查可用 `CAORS_VERIFY` 取得布尔结果。[求值与失败行为](docs/reference/error.md#不变量与诊断)

- 移除 `caors/core/locator.h` 和 `locator<T>`。将原来的 `get()` 改为使用宿主传入的服务引用，可选服务用指针表示。原来用 `with()` 注入测试服务的调用方可直接传入测试实例。升级安装包时使用干净前缀，避免继续包含旧头文件。

- `guid` 移入 Base，新增 UUIDv4、UUIDv5、编译期字面量、按字节排序和写入调用方缓冲区的格式化接口。[GUID 迁移与用法](docs/reference/core.md#guid)

- Base 错误状态改为保存标准错误分类和值。Meta 注册失败请比较 `meta::registration_errc`，序列化读写与 schema 校验失败请比较 `serialization::errc`。旧 `error_domain`、`domain()` 和 `rethrow_as` 已移除，`value()` 返回分类内的整数。宿主和动态库须一起重编译。[错误迁移说明](docs/reference/error.md#错误分类与迁移)

- 动态库加载和关闭改用 `platform::library_errc`，移除 `error_domain::platform`。调用方可直接转换为 `std::error_code`；检查 `close()` 失败时请改用 `if (!status)`。使用这些接口的宿主与动态库须一起重编译。[动态库错误迁移](docs/reference/error.md#动态库错误)

- `small_vector` 移入 Base，旧头和类型名称仍可用。原来传入旧资源指针的代码须改传标准 PMR 引用，显式复制或移动构造可传 `allocator_type`。普通复制改用固定默认资源，移动赋值保留目标资源，交换前两端资源须等价。使用该类型的宿主和动态库须一起重编译。[内联容器与资源传播](docs/reference/memory.md#base-容器)

- 驻留名称移入 Base。将 `string_name_hash` 改为 `string_name::hash`；`find("")` 返回空名称，文本排序按字节字典序。原 `name.string(resource_pointer)` 请改传标准 PMR 引用，或从 `view()` 复制到旧资源。宿主和使用名称的动态库须一起重编译。[驻留名称参考](docs/reference/core.md#string_name)
- 新增使用 Base 分配器的标准容器别名。类型化 JSON reader 的对象字段名使用读取期间的暂存资源，扫描未登记字段时不再扩充名称池。[Base 容器](docs/reference/memory.md#base-容器)

- `result<T, E>` 改为互斥存储，失败时只构造 E。使用旧 `.status` 和 `.value` 字段的调用方须迁移并重编译；序列化和显式原生身份登记已接入。[Result 迁移说明](docs/reference/error.md#result)

- 新增 `caors::base::allocate/deallocate` 和 `create/destroy`。普通堆分配可以在共享同一 Runtime 的另一模块或线程仅凭指针释放，统计归入原标签。[普通堆使用说明](docs/reference/memory.md#base-普通堆)

- 新增 Base 显式原生类型身份。各模块在共享头中声明相同键即可经同一 Runtime 登记；声明冲突可通过返回状态识别。Meta 对这些类型使用同一编号，调试查询返回编码键。使用进程内编号的宿主和动态库须一起重新编译。[类型身份与迁移](docs/reference/meta.md#type_id)

- 新增 Base 固定 PMR 资源、按原标签统计的等价资源及非传播分配器。字符串驻留表使用固定资源。[内存资源参考](docs/reference/memory.md#base-的固定-pmr-资源)

- 修复 Meta 为禁止复制的自定义序列生成复制函数导致的编译错误。此类序列可通过反射视图借用访问。[值与视图](https://github.com/synchronized/caors-core/blob/v0.8.0/docs/reference/meta-values.md#当前-any-的复制限制)

- 移除 Object 专用注册、查询、工厂头文件和对应导出符号。动态创建实例改用显式 Meta 工厂，返回值拥有实例。使用旧入口的消费者须迁移后重编译。[对象迁移说明](docs/reference/objects.md#对象类型-api)

- 删除公共 Plugin 模块及 `error_domain::plugins`。使用 `caors/platform/shared_library.h` 加载动态库；宿主自行提供插件 ABI、版本协商和服务协议。旧二进制插件迁移时须核对 Runtime 与 ABI 兼容性。[迁移指南](docs/guides/plugin-integration.md)

- 删除 `plugins::plugin_manager`、其只读句柄 `plugins::plugin` 及卸载诊断。插件索引、启动和关闭顺序迁到宿主，注册层通过宿主传入的共享所有者保活动态库。[迁移步骤](docs/guides/plugin-integration.md#显式注册与宿主关闭)
- 移除仅供旧管理器诊断使用的 `registry_layer::lease_count()` 和 `local_size()`。宿主可通过弱引用观察模块所有者是否已释放。

- 移除 `plugins::plugin_library_lease` 和 `plugin_binary::library_lease()`。创建注册层时，宿主通过 `meta::registry_layer_options::lifetime_owner` 传入共享所有者，注册记录析构后释放。使用注册层选项的二进制须重新编译。[迁移说明](docs/guides/plugin-integration.md#宿主显式保活插件对象)

- 移除 `plugin_registration_scope`、`plugin_cleanup_result` 及其任务和擦除值阻止标志。宿主接管事件断开、请求取消及执行器清理。宿主按 ABI owner 撤销已发布服务，仍通过 registry layer 跟踪旧视图和在途反射调用。[迁移说明](docs/guides/plugin-integration.md#宿主显式保活插件对象)

- 移除 `objects::manager`、`objects::object_index` 以及对应公共头和导出符号。宿主接管实例、ID/GUID 映射与延迟销毁，旧句柄的 `{id,type}` 和持久引用的 GUID 数据格式继续可读。[所有权迁移](docs/reference/objects.md#宿主对象所有权)

- 经基类引用读写已有派生对象可使用普通反射注册，支持多继承中位于非零偏移的对象基类。使用多态封装时，宿主须在本次上下文注册实际 C++ 派生类型。未注册的子类沿用父类逻辑 ID 时，写出会报告 `missing_type`，读入已有目标会报告 `invalid_type`。

- 移除 `objects::make_object_ref_resolver(manager)`、`objects::object_ref_resolver` 和旧 manager 多态工厂适配器。运行期整数 ID 的映射由宿主维护。
- 删除序列化执行路径未使用的 `context.resolvers.factories`、`effective_polymorphic_factory()` 和 `polymorphic_factory_ops`。定制反序列化构造使用 `context.resolvers.construction`。上下文布局已变，宿主与插件须使用同一版本头文件重新编译。

- 移除 `objects::make_persistent_object_ref_resolver(manager)`。持久对象引用可直接读为可空 GUID，由宿主解析。保留旧指针字段时，宿主可提供 GUID 映射回调。[迁移示例](docs/reference/objects.md#宿主对象所有权)

- 移除插件清单解析、插件语义版本及依赖排序接口。宿主负责解释清单并确定库路径与加载顺序，见[插件集成](docs/guides/plugin-integration.md)。

- 通用类型注册改为显式选择旧 Object 工厂。原先依赖自动对象注册的调用方需要包含 `caors/object/registration.h`，将注册入口替换为 `objects::object_type<T>(...)`。普通反射类型继续使用 `registration::type_<T>(...)`。

- 通用序列化头文件已移除对旧 Object 管理和引用适配器的传递包含。使用旧 Object 指针或句柄的 codec 时，请显式包含 `caors/object/serialization.h`。

- JSON 和 MessagePack 在读写字符串或字段名时拒绝非法 UTF-8。MessagePack 编码失败会释放已写入的临时缓冲区。

- `read_json_from` 在字段策略或迁移需要先构建 DOM 时使用上下文指定的结果内存资源。
  直接解析 JSON 时也可通过 `parse_json(text, options, result_resource)` 指定资源。

- 修复 MessagePack 输入有多余尾部字节时，失败结果仍持有已解析根值的问题。

- 修复同步 signal 在监听者抛出异常后持续积累已断开槽的问题，嵌套广播也会在最外层退出时清理。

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
