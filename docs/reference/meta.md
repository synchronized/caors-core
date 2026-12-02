<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Meta

本文档说明 CAORS 类型元数据层的当前设计。`meta` 不是运行期游戏 ECS，而是围绕 `string_name` 和
`type_id` 组织 C++ 类型、对象、反射和序列化元信息的共享底座。脚本或动态类型后续应放到独立注册系统，
再通过上层 resolver 统一查询。`string_name` 定义在 `caors/core/string_name.h`，完整说明见
[core.md](core.md)。

## 序列能力的查询与装配

包含 `caors/meta/cap/sequence.h` 后，`type.capability<meta::cap::sequence>()` 返回
`sequence_facade`。它可查询元素类型和固定长度。Facade 绑定同一注册代、同一原生类型的
`any_ref` 后得到 `cap::sequence_view<Access>`，其 `at(i)` 返回按下标重新定位的元素位置。
`as_const()` 保留同一份绑定并降为只读。也可直接使用 `host.capability<meta::cap::sequence>()`。

稳定 GUID 由 `caors/meta/cap/sequence_identity.h` 中的独立协议提供。普通序列只需实现
`sequence`。适配者在对应能力目录提供强类型 Traits，通过 `capability_model<C, Traits>`
生成绑定。注册表可为同一协议整体覆盖固有绑定。其余内置能力的迁移范围见
[Meta 设计](../plans/foundation/meta.md)。

## 映射与集合

`meta::cap::map` 和 `meta::cap::set` 的公共入口分别为 `caors/meta/cap/map.h` 和
`caors/meta/cap/set.h`。两者都支持按宿主的比较器或哈希等价关系检查键，键必须与绑定的原生类型和注册代相符。
映射的 `find(key)` 返回拥有键副本的位置。删除键后位置暂不可用，重插等价键后可重新访问。
`visit` 同步传递只读借用，回调返回 false 停止，遍历期间禁止修改容器结构。
可写映射的 `insert(key, std::move(candidate))` 在成功时消费候选，可写集合的 `insert(key)` 复制键。

## 可空值

`caors/meta/cap/optional.h` 提供 `meta::cap::optional`。通过该协议取得的
`view.value()` 保存元素位置，即使宿主为空也可创建。位置的 `set` 仅修改已有值。
`view.emplace(std::move(candidate))` 重建元素，成功后清空候选。`view.reset()` 销毁当前元素。
重建后应从位置重新取得借用，先前的指针随原元素寿命结束而失效。

## 分支值

`caors/meta/cap/variant.h` 提供 `meta::cap::variant`。Facade 按下标查询候选类型。
View 的 `index()` 在 valueless 状态返回空；`value()` 固定当前分支的下标。
`alternative(i)` 可在该分支尚未激活时创建位置。切换分支后，原位置暂不可用；
切回同一下标后可从位置重新借用当前值。所有候选均能安装时，标准适配才提供切换操作。

## 身份引用

`caors/meta/cap/identity_reference.h` 提供单 GUID 引用协议。领域适配声明宿主类型、
具有共享原生身份的域标记类型、声明目标类型及强类型读写函数。通过
`capability_model<identity_reference, Traits>::make()` 生成绑定，使用 Registry Builder 显式登记。
Facade 的 `domain()` 返回进程内共享类型 ID，`target_type()` 在宿主注册代内查询声明目标。
View 读取或写入宿主保存的 GUID，nil 表示空引用；目标解析与加载由领域处理。

## 原生表达

`caors/meta/cap/representation.h` 提供纯类型级协议。用 `type.capability<meta::cap::representation>()` 取得
Facade，分别通过 `can_encode()` 和 `can_decode()` 查询方向。调用 `to_representation` 或
`from_representation` 时传入同代、精确原生类型的借用，返回拥有转换结果的 Any。
强类型适配可返回原生值或 `result<T>`。显式登记的表示类型链在注册表冻结时检查循环。

## 设计目标

`meta` 第一阶段解决几件事：

- 用 `string_name` 保存运行期去重后的类型名。
- 用 `type_id` 表示共享 CAORS Runtime 分配的进程内类型句柄。
- 用 `type_guid` 保存可选的稳定类型标识。
- 用注册表内部 meta 类型记录保存类型名、稳定 GUID、父类型、属性和成员方法。
- 用 `meta::type` 暴露 C++ 类型布局、默认构造、复制、析构、赋值和运行期视图能力。
- 用 `meta::type` 暴露类型形态、通用类型关系和具体访问能力。
- 用可选 factory capability 保存资源感知构造策略，供普通类多态反序列化等需要运行期创建值的路径使用。
- 用 `meta::type` 作为对外只读类型视图，避免直接暴露注册表内部数据。
- 用 `meta::context` 定位当前使用的 `meta::registry`，默认上下文覆盖普通全局用法。
- 用 `meta::registry` 集中处理 meta 类型注册、查找、继承关系判断和 capability / metadata 查询。
- 避免对象系统、meta 属性/方法和序列化系统各自重复实现类型注册和属性/方法索引逻辑。

当前不会包含：

- 运行期实体 ECS。
- 脚本或动态类型注册中心。
- system 调度。
- 对象生命周期管理器。
- 序列化格式。

属性和成员方法现在直接保存在 `meta` 类型记录上；不再保留独立 `reflection` 模块。
对象、资源和序列化等领域能力仍由对应模块基于 `meta` 扩展。

新代码可以直接包含 `caors/meta.h` 使用完整类型元数据 API；如果只需要局部能力，也可以包含对应子头文件：

- `caors/meta/type_id.h`：`type_id` 和 `meta::type_guid` 兼容类型别名。
- `caors/meta/identity_id.h`：`type_id` / `capability_key` 的进程内 identity 调试查询。
- `caors/core/type_guid.h`：`type_guid` 稳定类型标识。
- `caors/traits/type_name.h`：`traits::type_name<T>` 默认类型名映射。
- `caors/meta/cap/wrapper/traits.h`：`meta::cap::wrapper_traits<T>` 和 `meta::cap::wrapper_access<T>` 主模板。
- 各能力目录（如 `caors/meta/cap/sequence/traits.h`）提供对应容器的 traits 主模板。
- `caors/meta/type.h`：`meta::type` 只读类型视图和类型语义枚举。
- `caors/meta/type_creation.h`：调用 `meta::type::create()` / `create_value()` 时需要的完整依赖头。
- `caors/meta/context.h`：`meta::context` 和 `meta::default_context()` 注册表定位入口。
- `caors/meta/query.h`：`meta::resolve<T>()`、`meta::find<T>()`、`meta::id_of<T>()` 等查询入口。
- `caors/registration.h`：`registration::type_<T>(name)` 和 `registration::enum_<T>(name)` 跨模块注册入口。
- `caors/meta/property.h`、`caors/meta/method.h`：属性和成员方法只读视图。
- `caors/registration/type_builder.h`：普通类型的 meta、serialization 和 object 分段注册。
- `caors/meta/capability_traits.h`：capability key、traits 和类型/实例能力查询扩展点。
- `caors/meta/static_capability.h`：按 C++ 类型聚合静态能力的模块化扩展点。
- `caors/meta/capability_facade.h`：类型级 capability facade 基类，以及 factory/constructor facade。
- `caors/meta/type_ops.h`：内建 ops 聚合头；更细粒度可以包含 `caors/meta/ops/*.h`。
- `caors/meta/value_ops.h`：值布局、生命周期、factory 和 constructor 的底层 ops 结构体。
- `caors/meta/value.h`：`meta::value`、`meta::any`、`meta::any_ref`、运行期容器 view 和
  `meta::variant` 聚合头。
- `caors/meta/cap/intrinsic_traits.h`、`caors/meta/cap/wrapper/std.h`：STL/CAORS 类型的默认 traits 特化。
- `caors/meta/registry.h`：`meta::registry`、注册错误状态和注册 helper。

## 核心概念

### string_name

Meta 注册使用 `string_name::intern(text)` 保存名称，按文本查找已有类型、属性和方法使用 `string_name::find(text)`。查找未登记的文本不会扩大进程驻留池。名称的所有权、排序以及跨 DLL 使用约束见[驻留名称参考](core.md#string_name)。

### type_id

`type_id` 是单一 CAORS Runtime 内递增的运行期类型编号，零表示无效。Base 和 Meta 共享同一类型编号表。Base 的 `type_id_of<T>()` 只接受 `shared_native_type`，返回 `result<type_id, native_identity_status>`。成功时解引用取得编号，失败时用 `error()` 取得登记状态。Meta 查询已声明的类型时复用同一编号，其余类型在迁移期继续按编译器生成的 canonical C++ 名登记。

在各模块共同包含的头中声明类型，例如：

```cpp
#include <caors/base/native_identity.h>
#include <caors/traits/type_identity.h>

struct player { int score; };

template <> struct caors::traits::type_identity<player> {
  static constexpr std::string_view shared_key = "game.player";
  static constexpr std::uint32_t abi_revision = 1;
};

inline auto player_identity() {
  return caors::base::type_id_of<player>();
}
```

`shared_key` 必须是非空常量字符串。可选的 `guid()` 返回 `caors::type_guid`，全零表示未指定。未指定 `abi_revision` 时使用 1。库内置算术类型和 `std::nullptr_t`，支持由共享类型组成的指针和 `std::pair`。查询忽略顶层 cv/ref，保留指针目标和模板实参的 cv。登记组合类型时先检查组成类型。

各模块须链接同一份 Runtime。首次成功登记复制键。大小、对齐、ABI 修订号或 GUID 不同的同键声明返回 `incompatible`，其他键占用同一非空 GUID 时返回 `duplicate_guid`。内存分配失败抛出 `std::bad_alloc`，该条目不会占用编号，之前已成功登记的组成类型继续有效。

需要处理冲突的宿主应先调用 Base 并检查登记结果。迁移期 Meta 的旧初始化路径保留 `noexcept`，登记失败会终止进程。布局检查只覆盖提供的描述，调用方仍须统一类型定义及工具链 ABI。Meta 调试快照对显式共享类型返回编码键，分配编号和键编码只供进程内使用。

```cpp
caors::registration::type_<player>("game.player");
caors::type_id id = caors::meta::id_of<player>();
```

类型注册后，也可以通过名称查询当前进程内的运行期 id：

```cpp
caors::registration::type_<player>("game.player");
caors::type_id id = caors::meta::id("game.player");
```

`type_id` 适合当前进程内的运行期查找，不适合作为序列化长期稳定 ID。需要长期稳定身份时使用
`type_guid`。

在 DLL 或插件边界，只要 host 和插件动态链接同一份 CAORS runtime，并使用相同编译器主版本、
标准库 ABI、公共类型定义和 CAORS 配置，同一 C++ 类型会获得相同 `type_id`。分别静态链接多份
CAORS runtime 的 DLL 不属于这一保证范围。跨进程或存档数据里的稳定身份仍使用 `type_guid`，
必要时再结合类型名和版本迁移策略。完整约束见 [DLL 与插件使用规范](../guides/plugin-integration.md)。

注册 C++ 类型时，注册表还会记录 `typeid(T) -> type_id` 的进程内映射。该映射只用于运行期 RTTI
辅助，例如普通 C++ 多态 wrapper 从 `Base*` 查到真实 `Derived` 类型；它不是类型身份来源，
也不承诺跨进程或跨 ABI 不兼容模块稳定。模板查询和类型注册不依赖该 RTTI map 生成主身份。

### type_guid

`type_guid` 是稳定类型标识，定义在 `caors/core/type_guid.h`，基于 `guid` 包装。它用于序列化、存档、资源引用和插件边界等需要长期稳定识别类型的场景。

```cpp
auto guid = caors::guid::parse("5ed39a97-7b20-4d87-86ac-e62a4a615b10");
caors::registration::type_<player>("game.player")
    .guid(caors::type_guid{*guid});
```

需要注意：

- 未显式传入时，`meta::type::guid()` 为 nil。
- `type_guid` 不应由 `type_id`、`string_name` 的运行期 entry 或哈希值派生。
- 修改类型名不应自动修改 `type_guid`，否则旧数据无法稳定识别类型。

### meta::type

meta 类型记录由当前 `meta::context` 指向的注册表内部保存，普通代码不直接构造或修改。对外查询统一返回
`meta::type`，它提供以下只读信息：

- `id`
- `name`
- `guid`
- `size`
- `alignment`
- `parent_id`
- `is_object`

`meta::type` 是当前类型系统的公共视图。`meta::resolve<T>()` 和 `meta::id_of<T>()`
可以为未显式注册的 C++ 类型返回有效类型视图和运行期 `type_id`。
`size()` / `alignment()`、默认构造、复制、析构和赋值能力也通过这个视图查询。
`is_object()` 表示该类型是否是已注册 `meta::object` 或其派生类型；对象生命周期和工厂入口仍由
`objects` 模块提供。
`registered()` 表示该类型是否已经通过 `registration::type_<T>("name")` 写入稳定注册数据；只有已注册类型
才有稳定注册名、GUID、父类型、metadata 和动态 capability data。
`meta::find<T>()` 只查询已经注册的 C++ 类型；未注册类型即使能解析静态类型节点，也会返回空视图。
`registration::type_<T>("name")` 链式 builder 在 `commit()` 时一次性发布完整类型数据；发布后的
`type_record` 不再通过 builder 修改。已有 `meta::type` 视图引用稳定注册数据，重复提交同一类型会返回重复错误。
属性和成员方法也挂在同一份类型数据上，应在同一次注册提交前通过 `.meta()` 段写入。

identity 调试查询只用于诊断当前 runtime 已经分配过哪些 `type_id` / `capability_key`。它返回快照拷贝，
不修改 registry，也不表示对应类型一定已经注册：

```cpp
caors::type_id id = caors::meta::id_of<player>();

std::string_view canonical_name = caors::meta::find_identity_debug_name(
    caors::meta::identity_debug_domain::type, id.value());

caors::vector<caors::meta::identity_debug_record> records =
    caors::meta::identity_debug_snapshot(caors::meta::identity_debug_domain::type);
```

`meta::type` 是对外查询返回的只读视图：

```cpp
caors::meta::type type = caors::meta::resolve<player>();

if (type) {
  caors::type_id id = type.id();
  std::string_view name = type.name().view();
}
```

属性和成员方法可以直接通过 `meta::type` 查询：

```cpp
struct actor {
  int health = 100;
  int add_health(int value);
};

caors::registration::type_<actor>("game.actor")
    .meta()
    .property("health", &actor::health)
    .method("add_health", &actor::add_health)
    .commit();

caors::meta::type type = caors::meta::find<actor>();
caors::meta::property health = type.find_property("health");
caors::meta::method add_health = type.find_method("add_health").single();
```

属性、方法和实例也提供 `meta::value` 高层运行期入口，适合脚本、编辑器、消息系统等动态调用场景。
直接使用 `meta::value{42}` 会保存为运行期 `int64_t`。属性读取、属性写入、方法参数和方法返回会优先在
常见 tagged value 与目标 C++ 类型之间直接转换；当前覆盖布尔、整数、浮点、`string_name`、字符串和
`meta::object*`。`instance::call("fn", 5)` 采用高层动态语义，会优先把参数构造成 `meta::value`；
复杂 C++ 类型、引用参数和需要精确 C++ 类型的调用仍应使用 `meta::value::from_any(T)`、`set_any()`
或 `call_any()`。

调用入口按语义分层：

- `instance::get()` / `property::get_value()`：返回 `meta::value`，常见类型直接走 tagged value。
- `instance::set()` / `property::try_set_value()`：从 `meta::value` 写入，适合脚本、编辑器和消息层；
  `instance.set("health", 120)` 这类常见 C++ 标量调用也会先转换为 `meta::value`。
- `instance::call()` / `method::invoke()`：使用 `meta::value` 参数和返回值，作为普通动态调用入口。
- `get_any()` / `set_any()` / `call_any()` / `invoke_result_of()`：保留精确 C++ 类型、引用返回和高级调试语义。

```cpp
actor instance{};
caors::meta::instance object = caors::meta::view(instance);

object.set("health", caors::meta::value{120});

std::array<caors::meta::value, 1> args{
    caors::meta::value{5},
};
caors::meta::invoke_value_result result = object.call("add_health", args);

if (result.has_value()) {
  caors::meta::value returned = result.value();
}
```

按名字访问的 `instance::get()`、`instance::set()` 和 `instance::call()` 是便利入口，会在每次调用时
按名称查询属性或方法。初始化、编辑器面板刷新、脚本偶发调用可以直接使用；热点循环应先缓存
`meta::property`、`meta::method_set` 或具体 `meta::method`，循环里只绑定实例和参数：

```cpp
caors::meta::type type = caors::meta::find<actor>();
caors::meta::property health = type.find_property("health");
caors::meta::method_set add_health = type.find_method("add_health");

actor instance{};
caors::meta::instance object = caors::meta::view(instance);

health.try_set_value(object, caors::meta::value{120});

std::array<caors::meta::value, 1> args{caors::meta::value{5}};
caors::meta::invoke_value_result add_result = add_health.invoke(object, args);
```

高级精确 C++ 入口仍然保留：属性拷贝值使用 `property::get_any()` 返回 `any`，属性引用使用
`property::get_ref()` 返回 `any_ref`，属性精确写入使用 `property::try_set_any()`，方法完整调用结果使用 `invoke_result_of()` 返回
`invoke_result`。`invoke_value_result` 返回高层 `meta::value`，常见返回值会直接保存为 tagged value，
复杂返回值才回退为 `value::from_any()`，同时仍保留失败原因和 `void` 成功语义。

`find_property()` 和 `find_method()` 默认只查询当前类型声明的成员。需要查询父类成员时显式传入
`meta::member_search::include_bases`；同名成员由子类优先返回，遍历 API 仍只遍历本类型成员：

```cpp
auto inherited_id = caors::meta::find<player>().find_property(
    "id", caors::meta::member_search::include_bases);
```

`meta::type` 是轻量只读 view；类型已注册时引用所属 registry layer 中不可变的 meta 类型记录，并通过
layer lease 保证记录生命周期。primary layer 在发布后保持 append-only；detachable 插件 layer
从新 snapshot 移除后，旧 `meta::type` 不再允许访问插件能力。
未注册类型仍可以作为 C++ 类型视图参与 value、反射字段和序列化内部调度。需要查询类型信息时使用
`meta::type`。

类型查询按用途分为两条路径：

- `meta::resolve<T>()`：解析 C++ 类型视图，优先返回已注册 `meta::type`；没有注册时退回
  C++ 类型视图。反射、序列化、value 和对象模块在只需要布局、类型形态、内置 ops、
  static capability 或 codec 时统一使用这个入口。
- `meta::find<T>()` / `meta::find(name/guid)`：查询已注册类型。需要稳定名称、GUID、父类型、
  factory、反射属性、方法、metadata 或动态 capability 时使用这个入口；未注册 C++ 类型返回空视图。

`meta::type::scalar()` 暴露基础标量语义，覆盖 bool、字符、整数、浮点和常见字符串类型。
`std::int32_t` 与平台上的 32 位 `int` 如果是同一个 C++ 类型，会自然解析为同一个 type id；
`std::string` 和 `caors::string` 是不同 C++ 类型，但都报告为字符串标量。标量语义不等价于
显式 meta 注册，它只用于 value、序列化和工具层的默认类型擦除转换。

### meta::context

`meta::context` 是 meta API 的 registry 定位器。普通代码直接使用默认上下文：

```cpp
caors::registration::type_<actor>("game.actor").commit();
caors::meta::type type = caors::meta::find<actor>();
```

需要测试隔离、工具沙箱或插件注册隔离时，可以创建独立 registry 并显式传入 context：

```cpp
caors::meta::registry registry;
caors::meta::context ctx{registry};

caors::registration::type_<actor>(ctx, "game.actor").commit();
caors::meta::type type = caors::meta::find<actor>(ctx);
```

同一个 C++ 类型在不同 registry 中可以有独立的注册数据。`meta::resolve<T>(ctx)` 返回的
未注册类型视图也会绑定到该 context 的 registry，因此后续通过 `meta::type` 查询动态
capability 时会查找所属 registry。默认 `meta::resolve<T>()`、`meta::find<T>()`、
`registration::type_<T>(name)` 和 `registration::enum_<T>(name)` 都等价于显式传入
`meta::default_context()`。

### traits::type_name<T>

`traits::type_name<T>` 是 C++ 类型到 CAORS 类型名的默认映射。内置基础类型已经提供默认名称，例如：

```cpp
caors::traits::type_name<int>::value;   // "int"
caors::traits::type_name<float>::value; // "float"
```

用户类型可以通过特化 `traits::type_name<T>` 提供默认显示名，也可以直接通过
`registration::type_<T>("name")` 显式注册。默认显示名只用于属性、`any` 和容器视图的调试/展示回退，
不等价于 meta 注册；模板注册入口会把 C++ 类型和注册后的 `meta::type` 绑定起来，后续可以用
C++ 类型查询：

```cpp
caors::registration::type_<actor>("game.actor").commit();

auto type = caors::meta::find<actor>();
```

也可以使用 RTTR 风格入口：

```cpp
caors::registration::type_<actor>("game.actor")
    .guid(caors::type_guid{*guid})
    .commit();
```

如果类型需要表达 C++ 继承关系，推荐使用 typed parent 注册：

```cpp
caors::registration::type_<player>("game.player")
    .parent<actor>()
    .commit();
```

`.parent<actor>()` 不只保存 `parent_id`，还会保存 `player* -> actor*` 的安全 upcast 回调。普通类
多态序列化读入 `std::unique_ptr<actor>` / `std::shared_ptr<actor>` 时需要这份回调把新建的
`player` 对象交给声明基类 wrapper。`.parent(type_id)` 仍可用于只需要关系查询的场景，但不会提供
typed upcast 能力。

如果类型需要表达 C++ 嵌套类型关系，先把 nested 类型作为独立 meta 类型注册，再在 owner 的 meta
段记录关系：

```cpp
struct outer {
  struct inner {};
  enum class kind { local };
};

caors::registration::type_<outer::inner>("game.outer.inner").commit();
caors::registration::enum_<outer::kind>("game.outer.kind").commit();

caors::registration::type_<outer>("game.outer")
    .meta()
    .nested<outer::inner>("inner")
    .nested("kind", caors::meta::find<outer::kind>())
    .commit();

caors::meta::type outer_type = caors::meta::find<outer>();
caors::meta::type inner_type = outer_type.find_nested("inner");
```

`nested_count()` / `nested_name_at(index)` / `nested_at(index)` 用于遍历本类型声明的 nested 列表；
`find_nested(name)` 按 owner 内部使用的短名查询。nested 目标必须已经注册，否则提交返回
`meta::registration_errc::missing_type`。nested 关系不会把 owner 和 nested 类型合并成同一个生命周期单元，也不会隐式注册
nested 类型。

如果类型需要在运行期由序列化层创建，可以注册资源感知 factory：

```cpp
void* construct_player(caors::memory_resource* resource);
void destroy_player(caors::memory_resource* resource, void* value) noexcept;

caors::registration::type_<player>("game.player")
    .guid(player_guid)
    .parent<actor>()
    .factory(&construct_player, &destroy_player);
```

`.factory()` 无参数重载使用 `memory::make<T>()` / `memory::destroy<T>()` 注册默认构造策略，要求 `T`
可默认构造。带函数指针的重载用于不可默认构造类型，`destroy` 必须匹配 `construct` 的分配策略。
应用层需要创建运行期值时优先使用 `meta::type::create()`，它会先通过
`meta::type::get_capability<meta::factory_capability>()` 查询这里注册的 factory，再回退到静态类型节点的
默认构造。如果确实只需要 meta 层创建结果，可以使用 `factory_capability::construct(resource)` 直接返回
拥有生命周期的 `meta::any`；需要先填充对象再转移所有权时，使用
`factory_capability::construct_owned(resource)` 返回 `meta::owned_value`。裸指针构造和销毁只存在于底层
`factory_ops` / ops/model 实现中；需要把外部高级构造结果转成 RAII 句柄时，使用
`meta::make_owned_value()`。公开 facade 不暴露 `void*`，`any::default_construct()` 只表达静态
`value_ops` 的默认构造能力，不查询 factory。

如果类型需要按运行期参数列表构造，可以注册 constructor capability：

```cpp
struct actor {
  explicit actor(int health) : health(health) {}
  int health = 0;
};

caors::registration::type_<actor>("game.actor")
    .constructor<int>()
    .commit();
```

`constructor<Args...>()` 使用 `std::span<const meta::argument>` 参数列表做精确匹配：参数数量必须一致，
参数类型必须和 `Args...` 去 cv/ref 后一致；非 const 左值引用参数要求通过 `caors::arg(ref)`
传入可写引用。
`meta::type::create(arguments)` 会在 factory 之后查询 constructor，构造成功后同样由 `any`
保存匹配的内部销毁策略。也可以使用 `constructor_capability::construct(arguments, resource)` 直接获得
`meta::any`，或使用 `constructor_capability::construct_owned(arguments, resource)` 获得可延迟转移的
`meta::owned_value`。当前版本只支持一个 constructor 能力，右值引用参数需要通过
`caors::move_arg(...)` 显式传入；构造函数重载、默认参数和隐式类型转换后续再扩展。

`caors::meta::resolve<T>()` 是 C++ 类型到 `meta::type` 视图的入口；类型未显式注册时仍可能返回有效
`meta::type`，但 `registered()` 为 false。`caors::meta::find<T>()` 是 C++ 类型到已注册类型的入口，
未注册时返回空视图。`caors::meta::find(id/name/guid)` 是运行期已注册类型查询入口；按 `name` / `guid`
只能找到显式注册类型，按 `id` 也只查询 registry 中已发布的记录。需要未注册 C++ 类型视图时使用
`resolve<T>()`。
普通业务类型仍应通过 `caors::registration::type_<T>("name")` 显式注册，再通过统一 builder 的
`.meta()`、`.serialization()` 或对象自动注册能力一次性提交模块数据。

### 普通入口：facade 和 view

普通业务代码优先使用公开 facade，而不是直接操作内部 `type_record` 或 raw ops：

- 类型查询使用 `meta::resolve<T>()` 或 `meta::find<T>()`。
- 类型级顺序容器查询使用 `type.capability<meta::cap::sequence>()`，通过 Facade 读取元素描述和定长信息。
- 实例级查询使用 `ref.capability<meta::cap::sequence>()`，成功时通过 `view->at(i)` 访问元素位置。
- 跨 meta / object 的高层访问优先使用 `meta::type`、`meta::instance` 和对象模块自己的
  `objects::*` 入口。
- 公开 capability facade 不直接暴露 `void*`。需要返回未知类型值时使用 `meta::any`，
  需要引用已有对象时使用 `meta::any_ref` 或绑定后的 `*_view`；`void*` 只用于底层
  `*_ops`、model 和 `meta::detail` helper。

只有实现新的 capability facade、调试工具、序列化桥接或性能敏感适配层时，才直接使用
`meta::type::get_raw_ops<Ops>()`。

### 分层边界：type_record、registry、capability

当前 meta 层按公共 API、注册表和能力三类边界分工：

- `meta::type` 是统一类型视图。调用方通过 `meta::resolve<T>()`、`meta::find<T>()`、`meta::find(id)` 和
  `meta::type::get_capability<C>()` 查询类型身份、注册数据和能力。
- `meta::registry` 是注册后元数据和模块数据索引。只有显式 `registration::type_<T>("name")` 注册后的类型，
  才拥有稳定名称、GUID、父类型关系、属性、方法、对象数据和序列化 schema capability 等全局可查询数据。
- static capability 用于类型固有能力。能力由模块在编译期按 `T` 生成，例如
  `objects::ptr<T>` 访问函数、对象 handle 函数表和 `codec_traits<T>` 生成的 codec 函数表。
  它们通过 `meta::type` 查询，不要求类型先注册到 registry。
- dynamic capability 用于用户或插件扩展能力。它挂在已注册类型的 `type_record` 上，
  适合矩阵、图、脚本桥接、编辑器扩展等 CAORS 不内置的 concept table。公开写入入口是
  `registration::type_<T>("name").meta().capability(ops)`，由 CAORS 持有 `ops` 生命周期。
  `registration::type_<T>("name").meta().factory()` 也是该机制的高级封装，会把构造策略注册为内部
  `meta::factory_ops`，公开查询时返回 `meta::factory_capability`。

默认查询顺序是：`meta::type::get_capability<C>()` 先查静态能力，再回退到
注册类型数据上的动态能力。普通调用方应使用这个统一入口，不直接关心能力来自 C++ 类型事实
还是注册类型数据。
如果只剩 `type_id`，应先通过 `meta::find(id)` 找回 `meta::type` 视图；只有确实需要直接查运行期扩展时，
才使用模块自己的公开查询入口。

设计约束：

- C++ 类型事实只保存可由 `T` 推导的能力，不保存反射属性、序列化属性配置或对象注册数据。
- registry 保存注册后事实、metadata 和动态 capability，不复制未注册 C++ 类型视图中的布局、子类型和内置 ops 数据。
- static capability 不应承担用户插件协议；它适合编译期可见、进程内静态生命周期的模块能力。
- dynamic capability 不是 meta extension，也不替代业务类型注册；需要稳定名称、GUID 或跨模块 capability 查询时仍要注册
  meta 类型。

跨 EXE、DLL 和插件边界使用 meta API 时，同一进程必须只有一个 CAORS runtime。`meta::type`、
property/method view、`any`、`any_ref`、容器 view、capability facade 和 raw ops 都是当前 runtime
内的进程内对象，不是稳定 ABI 数据包。完整约束见 [module-boundary.md](../concepts/module-boundary.md)。

static capability 依赖模板特化可见性。用户类型及其 `codec_traits<T>`、object adapter 或自定义
`static_capability` 特化应放在同一个公共头或配套 adapter 头中，并在首次使用
`resolve<T>()`、`id_of<T>()`、`any::from<T>()` 等可能实例化静态节点的入口前包含。使用同一类型的
不同翻译单元必须采用一致的 adapter 边界；CAORS 不支持先实例化静态节点、再补充特化的包含顺序。
`caors/serialization.h`、`caors/object/serialization.h` 和各模块 adapter 聚合头用于建立这一边界。

### 内部结构：type_record 和 ops

每个 C++ 类型拥有一份静态 `type_record` 节点，其中直接保存布局、值操作、类型语义、内置 ops
和静态能力表；未注册结构类型也可以通过 `any`、`any_ref` 或反射属性携带的静态类型节点访问同一套能力。
显式注册后，registry 中的 `type_record` 复制这些固有字段，并增加属性、方法和动态扩展详情。
静态名称和稳定 GUID 统一由 `traits::type_identity<T>` 提供；默认名称兼容
`traits::type_name<T>`，object 模块将 `object_type_name/static_type_guid` 适配到同一入口。
显式注册名称或 GUID 与静态声明冲突时，pending 校验返回 `meta::registration_errc::inconsistent_type`，不会发布部分记录。
registry 重复遇到同一 `type_id` 时还会逐项比较布局、值操作可用性、类型语义、builtin 分支和
静态 capability；模型不同返回 `meta::registration_errc::inconsistent_type_model`，一致模型保持
`meta::registration_errc::duplicate_id` 语义。
普通用户通过 `meta::type`、`meta::resolve<T>()`
和 `meta::type::get_capability<T>()` 查询公开能力；需要实现自定义 facade、序列化桥接、编辑器适配或
性能敏感路径时，可以使用高级扩展入口 `get_raw_ops<T>()` 查询 raw ops 函数表。

静态类型节点内部按职责拆分：

- `type_layout`：保存 `size` 和 `alignment`。
- `value_ops`：保存默认构造、复制、析构和赋值的类型擦除函数；相关函数指针类型嵌套在
  `value_ops` / `factory_ops` 内部，定义在 `meta/value_ops.h`，公开 factory 查询使用
  `factory_capability`。
- `type_semantics`：保存该类型在反射、序列化和 value 模块中的运行期形态。
- `builtin_ops`：保存一个固定内置互斥函数表，例如间接值、容器存储、pair 或 tuple。
- `static_capabilities`：保存模块声明的静态能力表，例如对象指针、对象句柄访问函数表和
  serialization codec 函数表。

文件边界上，`meta/detail/type_record.h` 保存统一静态/注册类型节点及其可选详情；
`meta/detail/static_type_name.h` 负责静态节点默认显示名生成；
`meta/detail/static_type_record_model.h` 负责静态节点的语义填充和构建实现；
`meta/detail/builtin_ops_model.h` 作为内置 ops 聚合入口，只负责引入
`meta/detail/builtin/*.h` 并选择当前类型的内置 ops。
`builtin/indirect_ops_model.h`、
`builtin/pair_ops_model.h` 和 `builtin/tuple_ops_model.h` 分别负责对应能力的具名 static 回调和 `*_ops_model<T>`
生成。Map、Set、Variant 的绑定由各自的 `cap/map/model.h`、`cap/set/model.h` 和 `cap/variant/model.h` 生成。
`meta/detail/parent_cast_ops.h` 只保留类型层级 parent cast 能力；`meta/type_semantics.h`
只保留类型语义判断 helper。

#### ops / capability 术语约定

- `capability` 表示能力槽位或可查询能力，例如“这个类型是否具备序列化 codec 能力”。
- `*_ops` 表示某个 capability 的具体类型擦除操作表，通常由函数指针和少量只读元数据组成，例如
  `meta::cap::sequence_ops`、`objects::detail::ptr_ops`、`objects::detail::handle_ops` 和 `codec_ops`。
- `*_capability` 表示类型级公开 facade，封装 `meta::type` 和内部 `*_ops`，提供更适合用户代码调用的
  方法。可绑定的 capability 会声明 `view_type`；例如 `serialization::codec_capability` 可以直接读写序列化数据。
- 外部实例访问优先使用绑定后的 `*_view`，例如
  `any_ref.capability<meta::cap::sequence>()` 或
  `any_ref.get_capability<objects::ptr_capability>()`。`*_ops` 是 raw ops 函数表，面向高级扩展与内部适配，
  不作为普通业务代码的首选入口。
- `*_fn` 类型别名应尽量嵌套在对应 `*_ops` 内，例如 `value_ops::assign_fn`、
  `factory_ops::construct_fn`、`codec_ops::write_fn` 和 `objects::detail::ptr_ops::get_fn`；除
  `registration_fn` 这类独立回调外，不在模块命名空间顶层继续暴露函数指针别名。
- `*_ops_model<T>` 表示针对具体 C++ 类型 `T` 生成 `*_ops` 的 model 层。model 负责把 `T`
  的成员函数、traits 或 codec 策略转换成稳定生命周期的静态 `*_ops` 表；`*_ops_ptr_of<T>()`
  只作为内部取表入口。
- `*_ops_model<T>` 内部优先使用具名 static 回调组装函数表，避免把类型擦除回调散落在匿名 lambda
  或临时初始化表达式里。局部遍历适配可以使用短 lambda，但对外保存到 `*_ops` 的函数指针应来自
  明确命名的 model 回调。
- 静态类型节点的内置 ops 同样遵循这套规则：`indirect_ops_model<T>`、
  `pair_ops_model<T>` 和 `tuple_ops_model<T>` 负责生成内置访问函数表。Tuple 按索引展开每个元素的访问函数。
- `*_data` 保留给注册表 extension、配置数据或纯元数据结构，不用于命名一组运行期分发函数。
- `*_ops` 不是 C++ ABI 层面的虚函数表，不依赖继承；它只是 CAORS 内部统一的函数表命名。
- `capability_info` 保存 capability 的进程内 key、可选稳定名称、可选稳定 GUID 和版本号。`capability_key`
  仍是当前进程内查询 key，稳定元信息只用于诊断、工具链和未来插件协议协商。

`type_semantics` 描述以下语义：

- `kind`：值、枚举、裸指针、wrapper、顺序容器、集合容器、关联容器、二元组、tuple-like 或 variant-like 类型。
- `meta::cap::wrapper_semantics`：wrapper 或裸指针的处理语义，例如内联值或不支持。
- `indirect`：该类型是否具备一层间接值语义，例如裸指针或 wrapper。
- `nullable`：运行期值是否可能为空。

具体访问函数表由 `builtin_ops` 或模块 ops 持有，用来描述容器、指针、wrapper、
对象引用、pair、tuple 和 variant 访问能力。当前内置 ops 由 CAORS 定义，并且同一类型只会持有一个
对应 ops；内部通过 `meta::type::get_raw_ops<Ops>()` 查询：

- `meta::indirect_ops`：裸指针或 wrapper 的内部值访问、持值检测、重置和确保持值函数。
- `pair_ops` / `tuple_ops`：二元组和 tuple-like 的运行期访问函数。

模块静态能力通过 `meta::capabilities::module_static_capability_list<Module, T>` 声明。
`meta::capabilities::static_capability_modules<T>` 是模块 tag 聚合入口，默认包含 object、serialization
和 custom 三个模块 tag；外部模块可以特化 `extension_static_capability_modules<T>` 追加自己的 module tag，
再由 `static_capability_list<T>` 合并所有模块贡献的 `type_list<Capability...>`。`meta::type` 查询链路会把这些能力整理成一张静态
`capability_entry` 表。公开查询优先使用 `meta::type::get_capability<T>()` 或
`meta::type::has_capability<T>()`；该入口会先查询 C++ 类型静态能力，再回退到运行期
capability 索引。对象指针、对象句柄和 serialization codec 都通过 `meta::type` 的统一入口查询公开 facade；
内部 `objects::detail::ptr_ops`、`objects::detail::handle_ops` 和 `codec_ops` 只作为实现细节保留。

动态扩展能力通过 `registration::type_<T>("name").meta().capability(ops)`、`registration::type_<T>("name").meta().capability<Capability>()`
或内部稳定指针入口挂接到注册类型数据；类型必须通过 `registration::type_<T>("name").commit()`
注册。`meta::capabilities` 命名空间只保留静态能力提供者、
静态能力聚合列表和诊断工具。`capability(ops)` 会把一份用户自定义 concept table 复制或移动到注册类型数据中，
由 CAORS 持有其生命周期；查询仍通过 `meta::type::get_capability<Capability>()` 或
对应 facade 查询。默认用户 capability 返回只读指针；内置公开
facade 可以通过 `type_capability_traits` 返回轻量对象。拿得到 C++ 类型 `T` 时，也可以通过
`meta::capabilities::get<Capability, T>()` 直接查询静态能力。serialization codec 会作为静态能力接入
`meta::type` 查询链路，并通过 `serialization::codec_capability` facade 暴露；当运行期只剩 `type_id` 时，应先通过
meta registry 找回 `meta::type`。

capability 和 registry 的边界：

- C++ 类型静态能力适合“编译期已知 C++ 类型即可生成”的只读函数表，例如对象指针访问函数、
  句柄访问函数和 `codec_traits<T>` 生成的 codec 操作表。
- 动态能力查询统一通过 `meta::type::get_capability<T>()`。当调用方只剩 `type_id` 时，应先通过
  `meta::find(id)` 从目标 registry 找回 `meta::type`，再查询 capability。
- 公开写入动态能力时优先使用 `registration::type_<T>("name").meta().capability(ops)`，让 CAORS 持有用户自定义
  concept table。内部模块如果已经拥有进程生命周期的静态函数表，可以使用指针注册入口。
  如果能力来自 `static_capability<Capability, T>`，可以在类型注册后使用
  `registration::type_<T>("name").meta().capability<Capability>()`。
- 普通调用方优先使用 `meta::type::get_capability<T>()`。该入口统一处理 C++ 类型静态能力和注册类型数据
  fallback，避免业务代码分别理解两套存储位置。
- capability 不是 meta extension。它不拥有类型注册数据，也不表示该 C++ 类型已经注册到
  `meta::registry`。需要稳定名称、GUID、父类型、反射属性、序列化属性配置或对象工厂时，仍应显式注册
  meta 类型，并通过统一 registration builder 写入对应模块数据。
- `capability_key` 由共享 CAORS runtime 按 capability 的 canonical C++ 类型名称驻留。同一 runtime、
  相同工具链和 ABI 配置下，host 与 DLL 会获得相同 opaque key；它不承诺跨 runtime、跨进程或
  存档稳定。需要插件协议、脚本模块或工具链发现能力时，仍应特化 `capability_traits<T>` 提供稳定
  name/guid/version，并在协议层处理冲突和版本兼容。
- 多模块静态能力不应都挤到 `custom_static_capability_module`。外部模块应定义自己的 module tag，特化
  `module_static_capability_list<Module, T>` 贡献能力，再通过 `extension_static_capability_modules<T>`
  把 module tag 加入指定 C++ 类型的静态能力聚合列表。

统一 `value_type` / `key_type` 不作为公开 `type_record` 顶层属性暴露。普通值和枚举直接使用
静态节点自身的 `type_id`；裸指针、wrapper、sequence、set、associative 和 pair 的常见子类型关系缓存在
`type_record::semantics()` 内部，公开 API 通过 `meta::type::get_value_type()` /
`get_key_type()`、`property`、`cap::sequence_view`、`pair_view` 等视图查询。tuple 和 variant 的多元素关系仍由
对应能力视图按 index 查询。

类型形态和通用类型关系只从静态 `type_record` 节点查询，不再把语义数据、枚举 ops、容器 ops 或间接访问 ops
额外挂载到注册表。反射属性会保存声明类型的 `meta::type` 视图，因此
`std::vector<T>`、`std::optional<T>`、`std::tuple<...>` 这类结构类型不要求
自身注册为 meta 类型。未注册类型不会拥有反射属性、对象工厂或序列化 schema capability；如果
`traits::type_identity<T>` 能提供静态名称或 GUID，`type_name()` / `guid()` 仍可返回相应身份。
无静态名称的未注册业务类型名称为空，但仍可通过属性、`any` / `any_ref` 或嵌套容器元素携带的
`meta::type` 使用布局、值操作和运行期视图能力。

meta 不会因为存在 `traits::type_name<T>` 就在运行期隐式创建业务类型。需要稳定名称、GUID、对象工厂、
反射属性列表或多态序列化身份的 C++ 类型仍应通过 `registration::type_<T>("name")` 显式注册。

### meta::registry

`meta::registry` 是进程级全局类型元数据注册表。它直接管理 meta 类型记录，并在同一个 `type_id` 下保存属性、方法、对象、序列化等元数据。普通代码不需要创建 registry 对象：

```cpp
caors::error result = caors::registration::type_<actor>("game.actor").commit();
```

注册表只面向 C++ 类型。脚本或动态类型不应直接写入当前注册表，后续应放到独立系统，再由上层 resolver
统一查询。primary layer 是 append-only：meta 类型注册后不可清理或撤销，重复注册相同类型会返回
重复结果。插件可以先写入独立 draft layer；publish 后该 layer 同样不可变，detach 只会让新的
snapshot 不再包含整个 layer，不会原地删除 record。对象、序列化能力、属性和方法也遵循“发布后
不替换”的约束。primary view 可在进程生命周期内稳定使用；detachable layer 的旧 view 在 detach
后失效，但其 lease 会继续保活底层数据和动态库，直到最后一个引用释放。

插件必须在 `initialize()` 期间通过 Host meta registration extension 取得自身 draft registry，并使用
显式 `meta::context` 注册。插件不得使用默认 context，也不得直接向 primary 或其他外部 registry
注册；该规则同样适用于 `pinned_process` 插件。

registry 使用边界：

- 用 registry：需要全局稳定查询、按名称或 GUID 查找、跨模块 capability 查询、父类型关系、对象工厂、
  反射属性列表、序列化属性配置或多态构造。
- 不用 registry：只需要当前 C++ 类型的布局、构造/析构、容器视图、wrapper 视图、枚举转换、
  静态 capability 或 `any` / `any_ref` 的局部值访问。
- 模块注册入口应接收已经存在的 `meta::type`，或者由调用方先显式 `registration::type_<T>("name")` 注册业务
  类型。序列化等模块不应为了挂载 capability data 隐式创建业务类型注册记录。
- `meta::resolve<T>()` 返回 C++ 类型视图，未注册类型也可能有效；`registered()` 才表示
  registry 中已经存在稳定注册数据。
- `meta::find<T>()` 只查询已注册 C++ 类型；未注册类型返回空视图。
- `meta::find(name)` 和 `meta::find(type_guid)` 只查询已注册类型；未注册类型视图没有稳定 name/guid
  索引。
- registry 写入推荐集中在启动期、模块加载期或测试初始化阶段，之后调用 `meta::init_registry()` 做延迟注册和一致性校验；
  进入业务主循环和工作线程后只做只读查询。
- `meta::detail::*` 的 registry 写入入口只服务内部实现和专项 detail 测试。业务代码应通过
  `registration::type_<T>()` / `registration::enum_<T>()` / `meta::module()` 这类公开注册入口写入数据。

推荐生命周期：

```cpp
void register_game_types() {
  caors::registration::type_<actor>("game.actor")
      .meta()
      .property("id", &actor::id)
      .commit();
}

int main() {
  register_game_types();
  caors::meta::init_registry();
  run_app();
}
```

也可以把局部注册函数挂到自动注册列表，由 `meta::init_registry()` 统一执行：

```cpp
CAORS_META_REGISTRATION(register_actor_meta) {
  caors::registration::type_<actor>("game.actor")
      .meta()
      .property("id", &actor::id)
      .commit();

  return caors::error{};
}
```

`meta::init_registry()` 会先执行所有通过 `CAORS_META_REGISTRATION` 或内部延迟注册入口收集到的注册函数，
再校验 meta 层索引和父类型关系。它不会把注册表切换为只读；后续注册仍允许，但调用方需要自行保证不会和运行期查询形成业务竞态。

如果应用希望进入只读查询阶段，可以显式调用 `meta::freeze_registry()` 或
`meta::get_registry().freeze()`。`freeze()` 会执行尚未运行的延迟注册函数、校验 registry，然后冻结
primary 写入层；之后直接向 primary 提交类型、枚举、metadata 或 capability data 会返回 `meta::registration_errc::frozen`。
`registry::create_layer()`、`publish_layer()` 和 `detach_layer()` 仍可用于插件或模块热加载场景；已发布 layer
按各自生命周期参与 snapshot 查询，detach 后从新 snapshot 中移除。

registry 的长期内存按 layer 隔离。`registry_options::internal_resource` 指定 primary registry 状态和
默认 layer 资源；`registry_layer_options::internal_resource` 可以为单个插件 draft 指定独立资源，为空时
继承宿主 registry 的资源。发布不会迁移或复制 layer 数据；detach 只从新 snapshot 移除 layer，底层记录
要等旧 view、owning value、in-flight 调用和其他 lease 全部释放后才销毁。因此资源必须覆盖该 layer 的
完整 lease 生命周期，不能使用线程局部 scratch 或调用栈上的短生命周期资源。

属性/方法查询返回的容器属于调用方结果域；方法匹配、默认参数补全和内建转换使用调用选项中的 scratch
资源，为空时使用线程局部临时资源。同步调用结束后 scratch 会回滚，任何返回的 `meta::any`、参数值或
异步状态都不得引用其中的数据。

`CAORS_META_REGISTRATION(name)` 只是便利入口，不建议作为唯一主流程。它依赖静态对象把函数加入列表：
静态库中未被链接进最终程序的翻译单元不会执行注册；注册函数执行顺序也不应被依赖。需要精确控制初始化、
测试隔离或插件加载时，优先使用显式 `register_all()`。

注册表维护几类索引和类型记录：

- `type_id -> 内部 meta 类型记录`：运行期主索引，保存静态类型节点、父类转换、
  属性、方法、enum 值、metadata 和 capability。
- `typeid(T) -> type_id`：当前进程内 RTTI 查询索引，用于普通 C++ 多态辅助。
- `type_name -> type_id`：名称查询索引，可选。
- `type_guid -> type_id`：稳定身份查询索引，可选。

注册失败返回 `caors::error`，可直接与 Meta 注册错误枚举比较。

- `meta::registration_errc::invalid_type`：类型描述无效。
- `meta::registration_errc::duplicate_id`：同一个运行期类型记录已注册。
- `meta::registration_errc::duplicate_name`：同一个名称已注册。
- `meta::registration_errc::duplicate_guid`：同一个非 nil 稳定 GUID 已注册。
- `meta::registration_errc::missing_parent`：父类型未注册。
- `meta::registration_errc::missing_type`：nested 类型或其它被引用类型未注册。

业务代码使用 registration builder 注册类型数据和模块扩展：

```cpp
struct object_factory_meta {
  bool constructible = false;
};

caors::registration::type_<actor>("game.actor")
    .meta()
    .property("id", &actor::id)
    .serialization()
    .field("id")
    .commit();
```

### meta::module

`meta::module` 是挂在 meta registry 上的全局命名空间，用来注册不依赖实例的全局属性和全局函数。
类的 `static` 成员变量和 `static` 成员函数也按同一套 global 入口注册到 module 上；它们不属于某个
`meta::type` 的成员属性或成员方法，调用时不需要传入 instance。

module 的公开注册 API 只保留 `property()` 和 `function()`。底层 `module_record`、`property_record` 和
`method_record` 是内部存储结构，不作为普通扩展入口使用。

```cpp
int version = 1;

int add(int left, int right) {
  return left + right;
}

int offset = 10;

caors::meta::module("game")
    .property("version", &version)
    .function("add", &add)
    .function("add_offset", [offset](int value) { return value + offset; });

caors::meta::module_view game = caors::meta::find_module("game");
caors::meta::property version_property = game.find_property("version");
caors::meta::method_set add_function = game.find_method("add");

version_property.try_set_any(caors::any::from(2));

int left = 1;
int right = 2;
std::array<caors::argument, 2> args{
    caors::arg(left),
    caors::arg(right),
};
caors::meta::invoke_result sum = add_function.invoke_result_of(args);
```

module 和 class 的边界：

- `registration::type_<T>(name)`：注册 C++ 类型、成员属性、成员方法、父类型、factory 和类型级 capability。
- `meta::module(name)`：注册全局/静态属性和全局/静态函数，查询时通过 module 名称进入。
- `meta::module(name).function(name, callable)` 支持函数指针、静态成员函数指针、唯一
  `operator()` 签名的 lambda 和函数对象。带捕获 lambda 会由 module method 持有；泛型 lambda
  或重载 `operator()` 的函数对象需要先包装成唯一签名。
- module 上的 `property::get_any()`、`property::get_value()`、`property::get_ref()`、`property::try_set_any()`
  和 `property::try_set_value()` 不接收对象地址。
- module 上的 `method::invoke_result_of(args)` 和 `method_set::invoke_result_of(args)` 不接收对象地址；成员方法使用
  `invoke_result_of(object, args)`。
- module 上也可以使用 `property::get_value()` / `property::try_set_value(meta::value)` 和
  `method_set::invoke(span<const meta::value>)` 这类高层 `meta::value` 入口。
- 调用结果统一使用 `meta::invoke_result` 表达，可以区分调用失败、`void` 成功、拥有值返回和引用返回。

### 属性 schema

`meta::property_schema` 是属性自带的通用约束，直接保存在属性数据中。它适合表达配置、编辑器和工具层都能
理解的稳定语义，不用于描述具体序列化格式：

```cpp
struct texture_config {
  caors::string format;
  int priority = 1;
};

caors::registration::type_<texture_config>("game.texture_config")
    .meta()
    .property("format", &texture_config::format,
              caors::meta::registration::required(),
              caors::meta::registration::non_empty(),
              caors::meta::registration::one_of({"json", "binary"}),
              caors::meta::registration::default_value("json"))
    .property("priority", &texture_config::priority,
              caors::meta::registration::range(1, 100),
              caors::meta::registration::default_value(1))
    .commit();

caors::meta::property format =
    caors::meta::find<texture_config>().find_property("format");
const caors::meta::property_schema& schema = format.schema();
```

当前内置属性 schema 包括：

属性 schema 的注册 token 位于 `meta::registration` 命名空间：

- `registration::required()`：属性必须有有效值。
- `registration::non_empty()`：属性不能为空，主要用于字符串、`string_name` 等文本属性。
- `registration::range_min(value)` / `registration::range_max(value)` /
  `registration::range(min, max)`：属性数值范围。
- `registration::one_of({...})`：属性允许值集合。
- `registration::default_value(value)`：属性默认值，由上层配置或工具流程显式应用。

属性 schema 只放常见、跨模块可理解的约束。序列化属性名、属性 id、版本迁移、跳过属性等格式或持久化
策略应由 serialization 模块自己的 options 处理；不通用的工具扩展继续使用 metadata。

### metadata

类型、属性、方法和枚举项通过 `metadata()` 返回只读的 `meta::metadata_set`。使用
`type.metadata().find<M>()`、`property.metadata().find<M>()` 或 `entry->metadata().find<M>()` 查询原生注解。
缺少注解时返回空指针，查到的指针借用所属注册代。

使用 `registry_builder` 时，`.metadata(M{...})` 将注解登记到类型，`.property<&T::member>("name")(M{...})`
将其登记到指定属性。代理按声明下标定位，追加其他属性后仍可给先前的属性添加注解。单独保存代理时，
须先保存其所属的类型构建器，并在提交前使用。原有的 `.property<&T::member>("name", M{...})` 也可使用。
同一目标重复登记同一归一化类型会使整个类型提交返回 `registration_errc::duplicate_component`。
类型构建器的 `.emplace_metadata<M>(args...)` 可直接构造不可移动的注解。

`.constructor<Args...>()(M{...})` 和 `.factory<&fn>()(M{...})` 将注解登记到具体构造签名或工厂。
`type.constructions()` 按声明顺序返回只读签名，每项可用 `source()`、`parameters()` 和
`metadata().find<M>()` 查询。不同签名可各自登记同类型注解。相同参数类型和传递方式的构造函数、
同一个工厂或同一签名上的重复注解会使整份类型提交失败。调用签名时须持有并传入其所属注册代。

字符串键和 `meta::variant` 值保存在集合的一项 `meta::metadata_map` 中。以前直接遍历 `metadata()`
的调用方可用 `metadata().find<meta::metadata_map>()` 取得命名表。类型、属性和方法还可用
`find_metadata(key)` 直接读取其中一个值：

```cpp
caors::registration::type_<actor>("game.actor")
    .metadata("category", "gameplay")
    .metadata("spawnable", true)
    .commit();

caors::meta::type type = caors::meta::find<actor>();
const caors::meta::metadata_value* category =
    type.find_metadata(caors::string_name{"category"});
```

metadata 推荐使用 RTTR 风格的绑定语法。`meta::registration::metadata(key, value)` 创建一条写入项：

- `registration::type_<T>("name").meta().metadata(key, value)` 写入类型 metadata。
- `registration::type_<T>("name").meta().property(..., metadata(...))` 写入属性 metadata。
- `registration::type_<T>("name").meta().method(..., metadata(...))` 写入方法 metadata。
- 紧跟在 `registration::enum_<T>().value(...)` 后面的 `(...)` 写入枚举项 metadata。

普通类型属性和方法 metadata 通过 `registration::type_<T>("name").meta()` 分段注册：

```cpp
caors::registration::type_<actor>("game.actor")
    .meta()
    .metadata("category", "gameplay")
    .property("health", &actor::health,
              caors::meta::registration::metadata("display", "Health"),
              caors::meta::registration::metadata("range_min", 0),
              caors::meta::registration::metadata("range_max", 100))
    .method("damage", &actor::damage,
            caors::meta::registration::metadata("scriptable", true))
    .commit();
```

### 枚举项的类型化 metadata

`registry_builder` 和 `registration::enum_<T>()` 都支持在 `.value(name, value)` 后用括号登记注解。
同值别名可以分别携带注解。以下示例仅隐藏旧名称 `on`。

```cpp
enum class actor_state { idle, running };
struct editor_hidden {};
caors::meta::registry_builder builder;
auto declaration = builder.type<actor_state>(caors::guid::literal("1ec31218-de42-4723-ab91-dcbe1748afb3"));
declaration.value("idle", actor_state::idle)
    .value("running", actor_state::running)
    .value("on", actor_state::running)(editor_hidden{});
auto status = declaration.commit();
auto registry = builder.build().value();
auto state_type = registry.resolve<actor_state>();
auto values = state_type.capability<caors::meta::cap::enumeration>();
if (const auto* entry = values.find("on")) {
  bool hidden = entry->metadata().find<editor_hidden>() != nullptr;
}
```

`entries()` 按登记顺序遍历。`find(name)` 定位具体名称，`find(number)` 返回首个同值登记项。
`underlying_type()` 和 `is_signed()` 可查询底层类型和符号。

`caors/meta/metadata_set.h` 提供 `meta::metadata_set`。每项按去掉 cv/ref 的原生类型 ID 保存一份载荷；
同一项重复登记同类型会返回 `registration_errc::duplicate_component`。装配绑定时可用
`metadata().emplace<T>(args...)` 原位构造不可移动的注解。冻结后的查询返回只读借用，使用期间须持有有效注册代。
旧的 `registration::metadata("key", value)` 输入由原有枚举构建器接收，查询时先用
`entry->metadata().find<meta::metadata_map>()` 取得命名表，再用 `meta::find_metadata` 按键读取。

```cpp
namespace cap = caors::meta::cap;
actor_state state = actor_state::running;
auto view = caors::meta::any_ref::from(state).capability<cap::enumeration, cap::access::read_write>();
if (view) {
  auto number = view->read();
  auto facade = state_type.capability<cap::enumeration>();
  if (const auto* idle = facade.find("idle"))
    view->write(idle->value);
}
```

`read()` 保留底层符号并允许未命名值。`write()` 检查符号和底层范围，非作用域枚举还要求数值已登记。
反射属性和方法参数按名称解析时都接受同值别名。手工提供的绑定须声明 `data.underlying_type` 和与规范数值一致的 `data.is_signed`，使用 `capability_model` 时由模型填充。

metadata 不参与类型身份，不替代 `type_name` / `type_guid` / capability。需要决定运行期行为时，优先使用
明确的 capability、反射属性、属性 schema、序列化 options 或资源配置对象；metadata 只承载可选标签和
非标准工具提示。

## 高级扩展

### 自定义 capability

动态 capability 是高级扩展接口，不是普通 meta extension。公开写入入口挂在类型 builder 上：

```cpp
struct my_ops {
  int value = 0;
};

caors::registration::type_<actor>("game.actor")
    .meta()
    .capability(my_ops{42})
    .commit();
```

更接近 poly / concept table 的用法是把一组类型擦除函数注册为能力：

```cpp
struct matrix_ops {
  std::size_t (*rows)(const void*) = nullptr;
  std::size_t (*columns)(const void*) = nullptr;
  meta::any_ref (*element)(void*, std::size_t, std::size_t) = nullptr;
};

caors::registration::type_<matrix>("math.matrix")
    .capability(matrix_ops{
        &matrix_rows,
        &matrix_columns,
        &matrix_element,
    })
    .commit();

if (const matrix_ops* ops = caors::meta::find<matrix>().get_capability<matrix_ops>()) {
  // 调用方把对象地址交给 concept table，具体类型仍由注册时的 model 负责解释。
}
```

普通 capability、公开 facade 和 raw ops 的查询入口刻意分开：

- `meta::type::get_capability<T>()` / `has_capability<T>()`：面向普通运行期扩展能力。默认返回
  `const T*`，内置公开 facade 可特化为直接返回能力对象。
- `meta::type::capability<meta::cap::sequence>()`、`get_capability<objects::ptr_capability>()`
  和 `get_capability<serialization::codec_capability>()`：面向类型级公开 facade。
- `meta::type::get_raw_ops<T>()` / `has_raw_ops<T>()`：面向 `*_ops` 这类类型擦除函数表。调用点需要自行处理
  空指针、对象绑定和类型匹配。
- 实例级访问优先使用 capability 查询绑定后的 view，例如
  `any_ref::capability<meta::cap::sequence>()` 或
  `any_ref::get_capability<objects::ptr_capability>()`，避免业务代码直接传递 `void*`。

### raw ops

`meta::type::get_raw_ops<Ops>()` 返回类型擦除函数表指针，适合实现公开 capability facade、序列化或
编辑器适配器、调试工具，以及极少数需要绕过 facade 的性能敏感路径。它不是临时兼容入口，也不是废弃
API；它的约束是更接近 concept table，需要调用方明确绑定对象并保证类型匹配。

使用 raw ops 时应遵守以下边界：

- 返回值可能为空，调用前需要检查。
- raw ops 只描述类型能力，不绑定具体对象实例。
- 传入 `void*` / `const void*` 时，调用方必须保证对象实际类型和 ops 对应类型一致。
- 普通业务代码优先使用 `get_capability<Capability>()` 或
  `any_ref::get_capability<Capability>()`。
- 对外 API 如果需要暴露能力，优先包一层 `*_capability` 或 `*_view`，不要直接要求用户操作 raw ops。

典型模式是把 raw ops 封装进一个类型级 facade，再由 facade 绑定到具体实例；完整示例见下方用户自定义
capability 一节。

类型级 facade 可以再绑定到具体实例：

```cpp
std::vector<int> values{1, 2, 3};

auto sequence = caors::meta::resolve<std::vector<int>>().capability<caors::meta::cap::sequence>();
auto view = sequence.bind(caors::meta::any_ref::from(values));
```

用户自定义 capability 默认直接返回 `const Capability*`。如果希望对外也像内置能力一样返回 facade，
可以按能力形态分成两类：

- 纯类型级能力继承 `meta::type_capability_base<Ops>`，例如 factory、codec 或编辑器元信息查询。
- 绑定实例后使用的能力继承 `meta::capability_view_base<Ops>`，例如矩阵元素访问、容器视图或对象指针视图。

纯类型级能力只需要定义 `*_ops` 和 facade 类，不需要手写 `type_capability_traits`：

```cpp
struct matrix_factory_ops {
  matrix* (*create)() = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return create != nullptr;
  }
};

class matrix_factory : public caors::meta::type_capability_base<matrix_factory_ops> {
public:
  using base_type = caors::meta::type_capability_base<matrix_factory_ops>;
  using base_type::base_type;

  [[nodiscard]] matrix* create() const {
    return valid() ? ops_->create() : nullptr;
  }
};

auto factory = caors::meta::resolve<matrix>().get_capability<matrix_factory>();
matrix* value = factory.create();
```

实例级能力推荐同时提供类型级 facade 和实例级 view：定义 `*_ops` 函数表，让 view 继承
`meta::capability_view_base<Ops>`，再让 capability 继承 `meta::type_capability_base<Ops, View>`。
这样 `meta::type::get_capability<Capability>()` 返回类型级 facade，
`any_ref::get_capability<Capability>()` 返回绑定后的实例 view，并且不需要手写 `view_type` 和 `bind()`。

```cpp
struct matrix_ops {
  std::size_t (*rows)(const void*) = nullptr;
  std::size_t (*columns)(const void*) = nullptr;

  [[nodiscard]] bool valid() const noexcept {
    return rows != nullptr && columns != nullptr;
  }
};

class matrix_view : public caors::meta::capability_view_base<matrix_ops> {
public:
  using base_type = caors::meta::capability_view_base<matrix_ops>;
  using base_type::base_type;

  [[nodiscard]] std::size_t rows() const noexcept { return ops()->rows(data()); }
  [[nodiscard]] std::size_t columns() const noexcept { return ops()->columns(data()); }
};

class matrix_capability : public caors::meta::type_capability_base<matrix_ops, matrix_view> {
public:
  using base_type = caors::meta::type_capability_base<matrix_ops, matrix_view>;
  using base_type::base_type;
};
```

注册后可以直接从类型或实例查询：

```cpp
caors::registration::type_<matrix>("game.matrix")
    .capability(matrix_ops{&matrix_rows, &matrix_columns})
    .commit();

auto matrix_type = caors::meta::resolve<matrix>();
auto capability = matrix_type.get_capability<matrix_capability>();

matrix value{};
auto view = capability.bind(caors::meta::any_ref::from(value));
auto rows = view.rows();

auto direct_view = caors::meta::any_ref::from(value).get_capability<matrix_capability>();
```

这个 helper 解决的是重复编写 `type_capability_traits<Facade>`、`capability_view_traits<Capability>` 和基础存储的问题。
实例查询应传入 capability 类型；`any_ref::get_capability<View>()` 这类直接传 view 的旧查询方式不再保留。

推荐优先使用 Proxy 风格的 convention builder。它把“成员名”和“函数签名”分开描述，用户不需要手写
`ops`、`view`、调用参数名或 model：

```cpp
matrix make_matrix();

CAORS_META_DEF_MEM_DISPATCH(matrix_rows, rows);
CAORS_META_DEF_MEM_DISPATCH(matrix_columns, columns);
CAORS_META_DEF_MEM_DISPATCH(matrix_get, get);
CAORS_META_DEF_MEM_DISPATCH(matrix_set, set);
CAORS_META_DEF_TYPE_DISPATCH(matrix_create, create);
CAORS_META_DEF_FREE_TYPE_DISPATCH(matrix_make, make, &make_matrix);

using matrix_capability =
    caors::meta::capability_builder::add_convention<matrix_rows, std::size_t() noexcept>::
        add_convention<matrix_columns, std::size_t() noexcept>::
            add_convention<matrix_get, int(std::size_t, std::size_t)>::
                add_convention<matrix_set, void(std::size_t, std::size_t, int)>::
                    add_type_convention<matrix_create, matrix()>::
                        add_type_convention<matrix_make, matrix()>::build;

caors::registration::type_<matrix>("game.matrix")
    .capability<matrix_capability>()
    .commit();

auto type = caors::meta::resolve<matrix>();
auto capability = type.get_capability<matrix_capability>();
auto created = capability.create();
auto made = capability.make();

matrix value{};
auto view = caors::meta::any_ref::from(value)
    .get_capability<matrix_capability>();

view.set(1, 1, 42);
```

`CAORS_META_DEF_MEM_DISPATCH(dispatch_type, member_name)` 会定义一个 dispatch 类型。`add_convention`
使用该 dispatch 和 `R(Args...)` / `R(Args...) noexcept` 签名生成 capability。注册时如果目标
C++ 类型存在同名成员函数，`registration::type_<T>("name").meta().capability<Capability>()` 会自动生成并注册
对应 ops；实例访问时 `any_ref::get_capability<Capability>()` 返回绑定后的 view。

`CAORS_META_DEF_TYPE_DISPATCH(dispatch_type, member_name)` 定义类型级 dispatch。`add_type_convention`
会把同名静态成员函数接到类型级 facade 上，适合 `create()`、固定形状、类型级配置查询这类不需要绑定实例的能力。
如果类型级函数来自全局函数或自由函数，使用
`CAORS_META_DEF_FREE_TYPE_DISPATCH(dispatch_type, facade_method, function_pointer)`，第三个参数通常写
`&function_name`，生成的 facade 方法名由第二个参数决定。底层也提供
`caors::meta::proxy::free_function_dispatch<&function_name>` 作为函数来源扩展点，但它本身不生成具名 facade
方法，普通用户优先使用宏。
当前版本不处理重载自动选择，遇到重载成员时仍需要后续更完整的 Proxy DSL 或显式 model。

简单成员函数映射统一使用
`CAORS_META_DEF_MEM_DISPATCH + capability_builder::add_convention`。需要稳定具名
`ops/view/capability` 类型、额外状态、错误策略或特殊生命周期时，应手写
`*_ops`、`*_view`、`*_capability` 和必要的 `*_ops_model<T>`，或直接注册一份 `ops`。

如果能力由 `static_capability<Capability, T>` 提供，也可以只声明能力类型：

```cpp
caors::registration::type_<actor>("game.actor")
    .meta()
    .capability<my_ops>()
    .commit();
```

### 类型扩展数据

当前 `meta` 不再提供独立的 type extension 存储和 `extension_view<T...>` 查询。类型级模块数据统一走：

- capability：需要通过 `meta::type` 或 `meta::any_ref` 查询并提供行为时使用，可注册 owned data；
- metadata：只表达工具、编辑器提示、配置标签等轻量只读信息时使用；
- 模块自己的索引：需要批量扫描、热重载替换或复杂生命周期时由上层模块管理。

这样可以避免 type extension 与 capability data 重复表达“给类型挂一份动态数据”。模块间的服务发现由宿主协议管理。

Map 和 Set 通过绑定后的视图同步访问元素。支持迭代的绑定也可以直接使用范围 for。自定义适配和借用规则见[属性与方法参考](meta-properties-and-methods.md)。

## 线程安全边界

`meta::registry` 支持三种管理策略：默认 `locked_append_only`、显式冻结后的
`frozen_read_optimized` 和预留的 `manual_synchronization`。推荐在启动期或模块加载期单线程通过
registration builder 完成注册，并调用 `meta::init_registry()` 做延迟注册和一致性校验。进入运行期后，
业务主循环和工作线程应只做只读查询。

查询一致性由 registry snapshot 表达。默认 primary layer 仍走保守同步路径；调用
`meta::freeze_registry()` / `registry::freeze()` 后，primary 写入层冻结，后续查询可以走只读快路径。
插件或模块通过 `registry::create_layer()` 写入 draft，`publish_layer()` 后 layer 不可变并进入 snapshot；
新查询看到新的 snapshot，旧查询继续持有旧 snapshot。

普通 metadata、property/method 查找、capability/schema 查询和 `type::get_value_type()` /
`get_key_type()` 不进入插件函数指针，也不应使用调用级 guard。真正调用底层 ops 的路径仍会按
layer 生命周期处理：`pinned_process` layer 的 guard 是 no-op；`detachable` layer 在进入插件代码前
增加 in-flight 计数，detach/unload 时据此等待或返回 pending。

当前不会保证运行期并发写注册表的业务一致性。脚本类型、异步加载、卸载和热重载应放到独立注册系统中处理，
或通过插件 layer 的 publish/detach 边界进入 registry。

## 与对象和反射的关系

全局 `meta::registry` 是共享元数据层：

- 对象类型通过普通类型注册声明继承和可选工厂。需要动态创建实例的宿主从注册类型获取 `meta::factory_capability`。[对象类型 API](objects.md#对象类型-api)
- 属性和方法直接保存在 meta 类型记录关联的数据中，并通过 `meta::type` / `meta::property` / `meta::method` 对外查询；
  `meta::type` / `meta::property` 是兼容视图。
- 序列化 schema 作为 capability data 保存在全局 meta 类型记录中；它由统一
  `registration::type_<T>(name).serialization()` 在注册提交时写入，并在提交阶段校验字段配置能解析到
  对应 `meta::property`。公开查询优先使用
  `type.get_capability<serialization::schema_capability>()` 或 `serialization::find_schema(type)`。

这样对象、反射和序列化的全局注册入口不需要重复处理重名、重复 GUID、不一致类型描述和父类型缺失。
属性、方法、capability 和常规序列化 schema 查询应通过 `meta::type` 返回稳定只读视图。

## 当前已实现能力

- `type_id`：运行期类型标识。
- `type_guid`：稳定类型标识。
- `string_name`：运行期 interned 名称，定义在 `caors/core/string_name.h`。
- `meta::resolve<T>()`：查询 C++ 类型视图；未注册类型也可返回有效视图。
- `meta::find<T>()`：查询已注册 C++ 类型；未注册类型返回空视图。
- `meta::type::registered()`：判断类型视图是否带有稳定注册数据。
- `meta::id_of<T>()`：查询 C++ 类型的运行期类型 id；类型不要求已经显式注册。
- `meta::id()`：根据已注册类型名查询运行期类型标识。
- `traits::type_name<T>`：基础 C++ 类型到 CAORS 类型名的默认映射。
- 内部静态 `type_record` 节点：布局、值操作、类型语义、内置 ops 和静态能力表，不属于公开 API。
- `meta::cap::wrapper_traits<T>` / `meta::cap::wrapper_access<T>`：wrapper 类型语义和内部值访问扩展点。
- `meta::cap::sequence_traits<T>` / `meta::cap::set_traits<T>` / `meta::cap::map_traits<T>` / `meta::cap::pair_traits<T>` / `meta::cap::tuple_traits<T>` / `meta::cap::variant_traits<T>`：容器、二元组、tuple-like 和 variant-like 类型语义扩展点。
- `meta::type`：类型只读视图，注册数据可选。
- `registration::type_<T>("name")`：跨模块链式元类型注册入口；调用 `.commit()` 后发布类型数据。
- `registration::type_<T>("name")`：推荐的显式命名注册入口。
- `registration::enum_<T>("name")`：枚举类型注册入口；调用 `.commit()` 后发布枚举类型数据，注册后
  `meta::type::kind()` 为 `meta::type_kind::enumeration`。
- 枚举声明、别名、注解及按整数读写的接口见[枚举项的类型化 metadata](#枚举项的类型化-metadata)。
- `registration::type_<T>(name).parent<Base>()`：保存 C++ 父类型关系和安全 upcast 回调。
- `registration::type_<T>(name).meta().factory()` / `.factory(construct, destroy)`：给已注册类型注册运行期 factory，保存运行期值构造和销毁策略；查询时使用 `meta::type::get_capability<meta::factory_capability>()`，推荐通过 `factory_capability::construct()` 获取拥有生命周期的 `any`。
- `registration::type_<T>(name).meta().constructor<Args...>()`：注册运行期参数构造策略；查询时使用
  `meta::type::get_capability<meta::constructor_capability>()`，普通调用优先走
  `meta::type::create(arguments)` 或 `constructor_capability::construct(arguments)`。
- `meta::registry`：全局 meta 类型注册、按 id/name/guid 或 C++ 类型查询、继承关系判断和 capability / metadata 挂载。
- `meta::value`：高频动态运行期值，内联保存常见标量、`string_name` 和 `meta::object*`，
  通过 `any_ref` 表达非拥有 C++ 引用，通过 `any` 兜底表达拥有的精确 C++ 类型值；它面向脚本、
  编辑器、消息和动态调用，可持久化数据树仍使用 `meta::variant`。`property::get_value()`、
  `property::try_set_value(meta::value)`、`method::invoke()`、`method_set::invoke()` 和 `instance::call()`
  是当前高层动态调用入口；常见标量、字符串和对象指针会优先走 tagged value fast path。需要精确 C++
  拷贝或引用参数时使用 `property::get_any()` / `instance::get_any()` / `instance::call_any()`。
- `meta::run_registrations()`：执行已收集的延迟元数据注册函数。
- `meta::init_registry()`：执行延迟元数据注册函数并校验注册表；默认策略下不会阻止后续注册。
- `meta::freeze_registry()`：执行延迟元数据注册函数、校验并冻结全局 registry primary 写入层。
- `meta::validate_registry()`：只校验注册表，不执行延迟注册函数。
- `CAORS_META_REGISTRATION(name)`：定义一个延迟注册函数，函数体需要返回 `caors::error`。
- `meta::get_registry()`：进程内全局元数据注册表。

相关测试位于 `tests/meta/` 和 `tests/core/`，测试组织规则见 [tests/README.md](../../tests/README.md)。
