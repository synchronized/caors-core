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

`meta::cap::associative` 和 `meta::cap::set` 的公共入口分别为 `caors/meta/cap/associative.h` 和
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
- 用 `guid` 保存可选的稳定类型标识。
- 用注册表内部 meta 类型记录保存类型名、稳定 GUID、父类型、属性和成员方法。
- 用 `meta::type` 暴露 C++ 类型布局、默认构造、复制、析构、赋值和运行期视图能力。
- 用 `meta::type` 暴露类型形态、通用类型关系和具体访问能力。
- 在原生工厂签名中登记资源感知构造和销毁回调，供普通类多态反序列化等需要运行期创建值的路径使用。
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

- `caors/base/type_id.h` 提供进程内的 `type_id`。
- `caors/meta/identity_id.h`：`type_id` / `capability_key` 的进程内 identity 调试查询。
- `caors/base/guid.h`：`guid` 稳定类型标识。
- `caors/traits/type_name.h`：`traits::type_name<T>` 默认类型名映射。
- `caors/meta/cap/wrapper/traits.h`：包装形态与内部类型的反射 traits 主模板。
- 各能力目录（如 `caors/meta/cap/sequence/traits.h`）提供对应容器的 traits 主模板。
- `caors/meta/type.h`：`meta::type` 只读类型视图和类型语义枚举。
- `caors/meta/type_creation.h`：调用 `meta::type::create()` / `create_value()` 时需要的完整依赖头。
- `caors/meta/context.h`：`meta::context` 和 `meta::default_context()` 注册表定位入口。
- `caors/meta/query.h`：`meta::resolve<T>()`、`meta::find<T>()`、`meta::id_of<T>()` 等查询入口。
- `caors/registration.h`：`registration::type_<T>(name)` 和 `registration::enum_<T>(name)` 跨模块注册入口。
- `caors/meta/property.h`、`caors/meta/method.h`：属性和成员方法只读视图。
- `caors/registration/type_builder.h`：普通类型的属性、方法、能力和元数据注册。
- `caors/meta/cap/identity.h` 和 `caors/meta/cap/info.h` 提供能力身份与可选稳定描述。Proxy 协议生成器位于 `caors/meta/cap/proxy.h`。
- `caors/meta/cap/type_capability_base.h`：提供类型级协议句柄和宿主绑定。
- `caors/meta/cap/scalar.h` 提供标量类型查询和实例读写视图。
- `caors/core/storage_ops.h` 定义对象存储操作，`caors/meta/native_type_ops.h` 定义原生值初始化与赋值操作。
- `caors/meta/value.h`：`meta::any`、`meta::any_ref`、运行期容器 view 和
  相关值接口的聚合头。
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

`shared_key` 必须是非空常量字符串。可选的 `guid()` 返回 `caors::guid`，全零表示未指定。未指定 `abi_revision` 时使用 1。库内置算术类型和 `std::nullptr_t`，支持由共享类型组成的指针和 `std::pair`。查询忽略顶层 cv/ref，保留指针目标和模板实参的 cv。登记组合类型时先检查组成类型。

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
`guid`。

在 DLL 或插件边界，只要 host 和插件动态链接同一份 CAORS runtime，并使用相同编译器主版本、
标准库 ABI、公共类型定义和 CAORS 配置，同一 C++ 类型会获得相同 `type_id`。分别静态链接多份
CAORS runtime 的 DLL 不属于这一保证范围。跨进程或存档数据里的稳定身份仍使用 `guid`，
必要时再结合类型名和版本迁移策略。完整约束见 [DLL 与插件使用规范](../guides/plugin-integration.md)。

注册 C++ 类型时，注册表还会记录 `typeid(T) -> type_id` 的进程内映射。该映射供运行期 RTTI
辅助查询，仅在当前进程和兼容的 ABI 内有效。类型身份由共享的 `type_id` 表达。

### 稳定类型 GUID

稳定类型身份直接使用定义在 `caors/base/guid.h` 的 `caors::guid`。它用于序列化、存档、资源引用和插件边界等需要长期稳定识别类型的场景。

```cpp
auto guid = caors::guid::parse("5ed39a97-7b20-4d87-86ac-e62a4a615b10");
caors::registration::type_<player>("game.player")
    .guid(*guid);
```

需要注意：

- 未显式传入时，`meta::type::guid()` 为 nil。
- `guid` 不应由 `type_id`、`string_name` 的运行期 entry 或哈希值派生。
- 修改类型名不应自动修改 `guid`，否则旧数据无法稳定识别类型。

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
属性和成员方法也挂在同一份类型数据上，应在同一次注册提交前通过构建器直接登记。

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
    .property("health", &actor::health)
    .method("add_health", &actor::add_health)
    .commit();

caors::meta::type type = caors::meta::find<actor>();
caors::meta::property health = type.find_property("health");
caors::meta::method add_health = type.find_method("add_health").single();
```

属性和方法直接接收宿主借用。用同代的宿主类型创建借用，例如 `make_any_ref(registry.resolve<T>(), object)`。
只读宿主可以读取属性和调用 const 成员函数。
查找继承成员时，描述符按注册的继承关系调整宿主地址。对象须活过调用和返回的借用。

属性副本通过 `get_any()` 和 `try_set_any()` 读写。方法以 `argument` 借用实参，返回 `invoke_result`。

```cpp
int delta = 5;
actor object;
auto host = caors::meta::make_any_ref(type, object);
auto result = host.get_type().find_method("add_health").invoke(host, std::array{caors::arg(delta)});
if (const int* health = result.try_get<int>()) {
  // 读取调用后的生命值。
}
```

`find_property()` 和 `find_method()` 默认只查询当前类型声明的成员。需要查询父类成员时显式传入
`meta::member_search::include_bases`；同名成员由子类优先返回，遍历 API 仍只遍历本类型成员：

```cpp
auto inherited_id = caors::meta::find<player>().find_property(
    "id", caors::meta::member_search::include_bases);
```

已注册的 `meta::type` 借用所属 Registry 的类型记录。保存视图时，调用方须同时保留这一代的所有者。
未注册类型仍可以作为 C++ 类型视图参与 value、反射字段和序列化内部调度。需要查询类型信息时使用
`meta::type`。

类型查询按用途分为两条路径：

- `meta::resolve<T>()` 返回无注册代的原生类型视图，提供布局、原生操作和固有能力。
- 持有冻结代 `registry_ref r` 时，`r.resolve<T>()` 返回本代的类型视图，未登记的类型仍可使用固有能力。
  属性、方法、Metadata 和显式登记的 Codec 从该代读取。`r.resolve(id/guid/name)` 只查已登记记录，
  未命中返回空视图。`r.types()` 枚举这一代登记的类型，结果中的视图借用这一代。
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
capability 时会使用所属 registry。兼容入口 `meta::find<T>()`、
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
    .guid(*guid)
    .commit();
```

如果类型需要表达 C++ 继承关系，推荐使用 typed parent 注册：

```cpp
caors::registration::type_<player>("game.player")
    .parent<actor>()
    .commit();
```

`.parent<actor>()` 同时记录父类型身份和 `player* -> actor*` 的安全向上转换回调。`.parent(type_id)` 仅登记类型关系。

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
无参 `type.create(resource)` 依次尝试已登记工厂、无参构造签名和原生默认构造，返回拥有对象的 `meta::any`。显式选择构造来源时使用 `type.create(meta::construction_source::factory, {}, resource)`，由返回的 Any 负责销毁。

需要按参数创建实例时，可以登记构造签名：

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
`type.create(arguments)` 返回拥有值。`type.create(meta::construction_source::constructor, arguments, resource)` 返回可转移所有权的句柄。一个类型可登记多个构造签名；指定来源中恰有一个签名匹配时才调用，匹配失败或歧义返回空句柄。右值引用参数通过 `caors::move_arg(...)` 传入。冻结注册代要求参数类型也来自同一代，可用 `type.constructions()` 查看各签名及其注解。

`caors::meta::resolve<T>()` 是 C++ 类型到 `meta::type` 视图的入口；类型未显式注册时仍可能返回有效
`meta::type`，但 `registered()` 为 false。`caors::meta::find<T>()` 是 C++ 类型到已注册类型的入口，
未注册时返回空视图。`caors::meta::find(id/name/guid)` 是运行期已注册类型查询入口；按 `name` / `guid`
只能找到显式注册类型，按 `id` 也只查询 registry 中已发布的记录。需要未注册 C++ 类型视图时使用
`resolve<T>()`。
普通业务类型仍应通过 `caors::registration::type_<T>("name")` 显式注册，通过同一构建器登记属性、类型化元数据和能力，再调用 `commit()` 发布。

### 普通入口：facade 和 view

普通业务代码优先使用公开 facade，而不是直接操作内部 `type_record` 或 raw ops：

- 类型查询使用 `meta::resolve<T>()` 或 `meta::find<T>()`。
- 类型级顺序容器查询使用 `type.capability<meta::cap::sequence>()`，通过 Facade 读取元素描述和定长信息。
- 实例级查询使用 `ref.capability<meta::cap::sequence>()`，成功时通过 `view->at(i)` 访问元素位置。
- 跨 meta / object 的高层访问优先使用 `meta::type`、`meta::any_ref` 和对象模块自己的
  `objects::*` 入口。
- 公开 capability facade 不直接暴露 `void*`。需要返回未知类型值时使用 `meta::any`，
  需要引用已有对象时使用 `meta::any_ref` 或绑定后的 `*_view`；`void*` 只用于底层
  `*_ops`、model 和 `meta::detail` helper。


### 分层边界：type_record、registry、capability

当前 meta 层按公共 API、注册表和能力三类边界分工：

- `meta::type` 是统一类型视图。调用方通过 `meta::resolve<T>()`、`meta::find<T>()`、`meta::find(id)` 和
  `meta::type::capability<C>()` 查询类型身份、注册数据和能力。
- `meta::registry` 是注册后元数据和模块数据索引。只有显式 `registration::type_<T>("name")` 注册后的类型，
  才拥有稳定名称、GUID、父类型关系、属性、方法、对象数据和序列化 Schema 元数据 等全局可查询数据。
- CAORS 从固定的规范适配生成类型的固有能力。外部协议和覆盖绑定由 Builder 显式安装，随注册代持有。

协议查询优先使用所属注册代选定的绑定，再使用适用的静态绑定。类型上的描述数据由 `type.metadata().find<T>()` 查询。

设计约束：

- C++ 类型事实只保存可由 `T` 推导的能力，不保存反射属性、序列化属性配置或对象注册数据。
- registry 保存注册后事实、metadata 和动态 capability，不复制未注册 C++ 类型视图中的布局、子类型和内置 ops 数据。
- static capability 不应承担用户插件协议；它适合编译期可见、进程内静态生命周期的模块能力。
- dynamic capability 不是 meta extension，也不替代业务类型注册；需要稳定名称、GUID 或跨模块 capability 查询时仍要注册
  meta 类型。

跨 EXE、DLL 和插件边界使用 meta API 时，同一进程必须只有一个 CAORS runtime。`meta::type`、
property/method view、`any`、`any_ref`、容器 view、capability facade 和 raw ops 都是当前 runtime
内的进程内对象，不是稳定 ABI 数据包。完整约束见 [module-boundary.md](../concepts/module-boundary.md)。

CAORS 在固有类型描述中装配规范适配。领域模型在宿主创建的 Registry 中显式登记；同一原生类型在不同翻译单元使用相同的固有描述。

### 内部结构：type_record 和 ops

原生类型描述保存类型 ID、大小、对齐、存储表、原生构造与赋值操作，以及固有能力。静态类型节点和注册代中的记录借用该描述。属性、方法和显式能力绑定随注册代保存。
静态名称和稳定 GUID 统一由 `traits::type_identity<T>` 提供；默认名称兼容
`traits::type_name<T>`，object 模块将 `object_type_name/static_guid` 适配到同一入口。
显式注册名称或 GUID 与静态声明冲突时，pending 校验返回 `meta::registration_errc::inconsistent_type`，不会发布部分记录。
registry 重复遇到同一 `type_id` 时还会逐项比较布局、值操作可用性、类型语义和
固有能力的协议 ID 及绑定可用性；模型不同返回 `meta::registration_errc::inconsistent_type_model`，一致模型保持
`meta::registration_errc::duplicate_id` 语义。
通过 `type.capability<C>()` 查询协议。原生布局通过 `type.size()` 和 `type.alignment()` 查询。

- `type.storage_ops()` 借用 `core::storage_ops`，提供析构、可选的复制构造与无异常搬迁。析构可能抛异常的类型仍可通过 `any_ref` 借用，其存储表为空。
- `type.native_ops()` 借用 `meta::native_type_ops`。值初始化在未初始化的目标存储上构造对象，复制赋值和移动赋值作用于已有对象。各操作按类型支持情况提供。
- `meta::any` 通过 Core 存储管理自身构造的对象。满足大小、对齐和无异常搬迁要求的小对象内联存放，其余对象使用内存资源分配。显式复制可指定目标资源。使用自定义资源工厂创建的对象由对应的释放回调销毁。

序列的批量遍历、替换由选中的 `cap::sequence` 绑定提供。带 GUID 的整批替换还须匹配 `cap::sequence_identity`。
`cap::associative` 与 `cap::set` 分别提供符合自身键策略的查重和替换操作。冻结 Plan 在编译时取得这些操作。
覆盖标准绑定的元素映射、键视图或类型配置后，原模型的批量操作自动失效；适配器可以在绑定上提供自己的选择函数。
手工装配绑定时，`data.select_bulk(binding)` 可返回本绑定的操作表，或返回空指针表示不提供。映射和集合的整批恢复需要同时提供 `first_duplicate` 与 `replace`，前者使用目标容器的键等价规则，返回首个冲突下标或键数。身份序列的 `data.select_replace(sequence, identity)` 还接收位置绑定，只有两者描述同一组元素时才应返回安装函数。自定义表及其回调应活过借用该绑定的注册代。调用方和共享库须用同一版能力头文件重新编译。

`meta/detail/type_record.h` 保存类型节点及可选详情，`meta/detail/static_type_record_model.h` 构建静态节点。
`meta/detail/parent_cast_ops.h` 只保留类型层级 parent cast 能力；`meta/type_semantics.h`
只保留类型语义判断 helper。

#### 能力协议与绑定

- Contract 声明 `ops_type` 和 `facade_type`。需要额外配置时声明 `data_type`，需要绑定实例时声明 `view_type<Access>`。
- `cap::capability_binding<C>` 把函数表和配置作为整体保存。`type.capability<C>()` 取得 Facade，`ref.capability<C>()` 取得绑定到宿主的只读 View。
- 内置协议由 `cap::capability_model<C, Traits>::make()` 生成绑定。Proxy 生成的外部协议提供 `C::model<T>::make()`。两者都可通过类型 Builder 显式登记。

`type_semantics` 描述以下语义：

- `kind`：值、枚举、裸指针、wrapper、顺序容器、集合容器、关联容器、二元组、tuple-like 或 variant-like 类型。
- `meta::cap::wrapper_semantics`：wrapper 或裸指针的处理语义，例如内联值或不支持。
- `indirect`：该类型是否具备一层间接值语义，例如裸指针或 wrapper。
- `nullable`：运行期值是否可能为空。

二元组和 tuple-like 类型通过 `meta::cap::tuple` 的绑定视图访问。元素类型在宿主所属注册表中解析，函数表由 Meta 内部管理。

内置类型描述按固定的协议集合生成固有绑定。外部模块通过 `builder.type<T>(guid).capability<C>(binding).commit()` 向目标注册代安装扩展。该代绑定整体优先；其他注册代仍使用各自的绑定。运行期身份使用 `meta::cap::contract_id<C>()`，诊断名称、稳定 GUID 和版本可通过 `meta::cap::capability_traits<C>` 定义，使用 `meta::cap::capability_info_of<C>()` 读取。

统一 `value_type` / `key_type` 不作为公开 `type_record` 顶层属性暴露。普通值和枚举直接使用
静态节点自身的 `type_id`；裸指针、wrapper、sequence、set、associative 和 pair 的常见子类型关系缓存在
`type_record::semantics()` 内部，公开 API 通过 `meta::type::get_value_type()` /
`get_key_type()`、`property`、`cap::sequence_view`、`cap::tuple_view` 等视图查询。tuple 和 variant 的多元素关系仍由
对应能力视图按 index 查询。

类型形态和通用类型关系只从静态 `type_record` 节点查询，不再把语义数据、枚举 ops、容器 ops 或间接访问 ops
额外挂载到注册表。反射属性会保存声明类型的 `meta::type` 视图，因此
`std::vector<T>`、`std::optional<T>`、`std::tuple<...>` 这类结构类型不要求
自身注册为 meta 类型。未注册类型不会拥有反射属性、对象工厂或序列化 Schema 元数据；如果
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
统一查询。每个 Registry 只追加类型，重复提交由注册校验报告错误。模块向宿主传入的候选 Registry 显式注册。冻结后的属性、方法和能力与本代一起存活。

registry 使用边界：

- 用 registry：需要全局稳定查询、按名称或 GUID 查找、跨模块 capability 查询、父类型关系、对象工厂、
  反射属性列表、序列化属性配置或多态构造。
- 不用 registry：只需要当前 C++ 类型的布局、构造/析构、容器视图、wrapper 类型描述、枚举转换、
  静态 capability 或 `any` / `any_ref` 的局部值访问。
- 模块注册入口应接收已经存在的 `meta::type`，或者由调用方先显式 `registration::type_<T>("name")` 注册业务
  类型。序列化等模块不应为了挂载 capability data 隐式创建业务类型注册记录。
- `meta::resolve<T>()` 始终返回原生视图。在 `registry_ref` 上调用 `resolve<T>().registered()` 可判断本代是否登记了该类型。
- `meta::find<T>()` 只查询已注册 C++ 类型；未注册类型返回空视图。
- `meta::find(name)` 和 `meta::find(guid)` 只查询已注册类型；未注册类型视图没有稳定 name/guid
  索引。
- registry 写入推荐集中在启动期、模块加载期或测试初始化阶段，之后调用 `meta::init_registry()` 做延迟注册和一致性校验；
  进入业务主循环和工作线程后只做只读查询。
- `meta::detail::*` 的 registry 写入入口只服务内部实现和专项 detail 测试。业务代码应通过
  `registration::type_<T>()` / `registration::enum_<T>()` / `meta::module()` 这类公开注册入口写入数据。

推荐生命周期：

```cpp
void register_game_types() {
  caors::registration::type_<actor>("game.actor")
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
      .property("id", &actor::id)
      .commit();

  return caors::error{};
}
```

`meta::init_registry()` 会先执行所有通过 `CAORS_META_REGISTRATION` 或内部延迟注册入口收集到的注册函数，
再校验 meta 层索引和父类型关系。它不会把注册表切换为只读；后续注册仍允许，但调用方需要自行保证不会和运行期查询形成业务竞态。

如果应用希望进入只读查询阶段，可以显式调用 `meta::freeze_registry()` 或
`meta::get_registry().freeze()`。`freeze()` 会执行尚未运行的延迟注册函数、校验 registry，然后冻结
本代 Registry。冻结后提交类型、枚举、metadata 或 capability 会返回 `meta::registration_errc::frozen`。

`registry_options::internal_resource` 提供 Registry 的长期存储，资源须覆盖整个 Registry 的寿命。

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
- `guid -> type_id`：稳定身份查询索引，可选。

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
    .property("id", &actor::id, caors::serialization::field{})
    .metadata(caors::serialization::record{})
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
caors::meta::invoke_result sum = add_function.invoke(args);
```

module 和 class 的边界：

- `registration::type_<T>(name)`：注册 C++ 类型、成员属性、成员方法、父类型、factory 和类型级 capability。
- `meta::module(name)`：注册全局/静态属性和全局/静态函数，查询时通过 module 名称进入。
- `meta::module(name).function(name, callable)` 支持函数指针、静态成员函数指针、唯一
  `operator()` 签名的 lambda 和函数对象。带捕获 lambda 会由 module method 持有；泛型 lambda
  或重载 `operator()` 的函数对象需要先包装成唯一签名。
- module 上的 `property::get_any()`、`property::get_any()`、`property::get_ref()`、`property::try_set_any()`
  和 `property::try_set_any()` 不接收对象地址。
- module 上的 `method::invoke(args)` 和 `method_set::invoke(args)` 不接收对象地址；成员方法使用
  `invoke(object, args)`。
- 调用结果统一使用 `meta::invoke_result` 表达，可以区分调用失败、`void` 成功、拥有值返回和引用返回。

### 属性约束

内置属性约束定义在 `caors/meta/property_constraints.h`，与自定义注解共用 `property.metadata()`。每个属性只存储实际登记的注解。旧登记接口和冻结注册接口都支持 `meta::registration` 的便利函数。

```cpp
namespace reg = caors::meta::registration;
builder.type<texture_config>(texture_guid)
    .property<&texture_config::priority>("priority")(reg::range(1, 100), reg::default_value(1))
    .commit();

const auto property = registry.resolve<texture_config>().find_property("priority");
const auto* minimum = property.metadata().find<caors::meta::property_minimum>();
```

示例中的 `registry` 来自 `builder.build()`。查询返回只读借用，缺少对应约束时返回空指针。

| 登记函数 | 用 `metadata().find<T>()` 查询的类型 | 含义 |
| --- | --- | --- |
| `required(bool)` | `meta::property_required` | 配置值必须有效，`enabled` 记录开关 |
| `non_empty(bool)` | `meta::property_non_empty` | 文本配置值必须非空 |
| `range_min(value)`、`range_max(value)` | `meta::property_minimum`、`meta::property_maximum` | 包含端点的数值范围，两个端点可独立声明 |
| `one_of({...})` | `meta::property_choices` | 允许的字符串集合 |
| `default_value(value)` | `meta::property_default` | 默认值，存在此注解时其载荷也可以是 null |

`range(min, max)` 一次登记两个端点。旧 `registration::type_<T>()` 对重复约束沿用最后一次声明的值；冻结注册接口对同一属性重复登记同一端点或其他同类注解会拒绝提交。持久化字段在输入中是否必须出现，由 Serialization 的 `field::required` 决定。

### metadata

类型、属性、方法和枚举项通过 `metadata()` 返回只读的 `meta::metadata_set`。使用
`type.metadata().find<M>()`、`property.metadata().find<M>()` 或 `entry->metadata().find<M>()` 查询原生注解。
缺少注解时返回空指针，查到的指针借用所属注册代。

使用 `registry_builder` 时，`.metadata(M{...})` 将注解登记到类型，`.property<&T::member>("name")(M{...})`
将其登记到指定属性。代理按声明下标定位，追加其他属性后仍可给先前的属性添加注解。单独保存代理时，
须先保存其所属的类型构建器，并在提交前使用。原有的 `.property<&T::member>("name", M{...})` 也可使用。
同一目标重复登记同一归一化类型会使整个类型提交返回 `registration_errc::duplicate_component`。
类型构建器的 `.emplace_metadata<M>(args...)` 可直接构造不可移动的注解。

多个模块可以向同一个 `registry_builder` 提交独立扩展。例如，序列化模块先提供 Codec，
游戏模块随后提供稳定身份和属性，两次提交也可以交换顺序。

```cpp
auto codec = caors::serialization::cap::codec::of<player, player_codec>();
if (auto status = builder.extend<player>().capability(std::move(codec)).commit())
  return status;
return builder.type<player>(player_guid).property<&player::health>("health").commit();
```

`extend<T>().metadata(M{...})` 添加类型注解，`.property("health", M{...})` 给 T 直接声明的属性添加注解。
仅扩展类型注解或能力时，也可以由扩展创建原生类型的注册记录。跨提交的冲突在 `build()` 时报告，
`.error()` 给出错误码 `cause`、目标类型、属性名和发生冲突的注解或协议 ID。
`extension` 是本次扩展按提交顺序的零基下标，`previous_extension` 指出已有键来自哪次扩展；
键来自正式声明时后者为空。缺少属性声明时可补交类型后重试，重复键需要在新的构建器中更正。

`.constructor<Args...>()(M{...})` 和 `.factory<&fn>()(M{...})` 将注解登记到具体构造签名或工厂。
`type.constructions()` 按声明顺序返回只读签名，每项可用 `source()`、`parameters()` 和
`metadata().find<M>()` 查询。不同签名可各自登记同类型注解。相同参数类型和传递方式的构造函数、
同一个工厂或同一签名上的重复注解会使整份类型提交失败。调用签名时须持有并传入其所属注册代。

字符串键和不可变的 `core::value` 值保存在集合的一项 `meta::metadata_map` 中。以前直接遍历 `metadata()`
的调用方可用 `metadata().find<meta::metadata_map>()` 取得命名表。类型、属性、方法和枚举项均可用 `metadata().find(key)` 直接借用其中一个值。键或命名表缺失时返回空指针。

```cpp
caors::registration::type_<actor>("game.actor")
    .metadata("category", "gameplay")
    .metadata("spawnable", true)
    .commit();

caors::meta::type type = caors::meta::find<actor>();
const caors::meta::metadata_value* category =
    type.metadata().find(caors::string_name{"category"});
```

metadata 推荐使用 RTTR 风格的绑定语法。`meta::registration::metadata(key, value)` 创建一条写入项：

- `registration::type_<T>("name").metadata(key, value)` 写入类型 metadata。
- `registration::type_<T>("name").property(..., metadata(...))` 写入属性 metadata。
- `registration::type_<T>("name").method(..., metadata(...))` 写入方法 metadata。
- 紧跟在 `registration::enum_<T>().value(...)` 后面的 `(...)` 写入枚举项 metadata。

普通类型属性和方法 metadata 通过 `registration::type_<T>("name")` 直接登记：

```cpp
caors::registration::type_<actor>("game.actor")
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
旧的 `registration::metadata("key", value)` 输入由原有枚举构建器接收，按名称查询时使用 `entry->metadata().find(key)`。

```cpp
namespace cap = caors::meta::cap;
actor_state state = actor_state::running;
auto view = caors::meta::make_any_ref(state_type, state).capability<cap::enumeration, cap::access::read_write>();
if (view) {
  auto number = view->read();
  auto facade = state_type.capability<cap::enumeration>();
  if (const auto* idle = facade.find("idle"))
    view->write(idle->value);
}
```

`read()` 保留底层符号并允许未命名值。`write()` 检查符号和底层范围，非作用域枚举还要求数值已登记。
反射属性和方法参数按名称解析时都接受同值别名。手工提供的绑定须声明 `data.underlying_type` 和与规范数值一致的 `data.is_signed`，使用 `capability_model` 时由模型填充。

类型名称与 GUID 表达类型身份。注解的使用方定义其语义，例如配置校验器读取属性约束，序列化 Plan 读取记录和字段策略。

## 高级扩展

### 自定义 capability

外部扩展定义自己的 Contract，把操作和可选配置组成 `cap::capability_binding<C>`，通过类型 Builder 提交。类型查询与实例绑定复用所属注册代选定的同一份 Binding。描述性数据通过 `metadata().find<T>()` 查询。

类型级 facade 可以再绑定到具体实例：

```cpp
std::vector<int> values{1, 2, 3};

auto sequence = caors::meta::resolve<std::vector<int>>().capability<caors::meta::cap::sequence>();
auto view = sequence.bind(caors::meta::any_ref::from(values));
```

自定义协议用 Contract 声明 `ops_type` 和 `facade_type`。纯类型级协议可直接在 `meta::cap::type_capability_base<C>` 的派生类上提供查询。需要访问对象时，再声明 `template <meta::cap::access A> using view_type`，并让视图继承 `meta::cap::type_capability_view_base<C, A>`。将函数表和可选配置作为一份 `meta::cap::capability_binding<C>` 登记。`type.capability<C>()` 取得类型句柄，`ref.capability<C>()` 绑定只读视图，写入须显式请求 `cap::access::read_write`。[创建器与矩阵示例](../../tests/meta/capability/capability_test.cpp)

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
    caors::meta::cap::capability_builder::add_convention<matrix_rows, std::size_t() noexcept>::
        add_convention<matrix_columns, std::size_t() noexcept>::
            add_convention<matrix_get, int(std::size_t, std::size_t)>::
                add_convention<matrix_set, void(std::size_t, std::size_t, int)>::
                    add_type_convention<matrix_create, matrix()>::
                        add_type_convention<matrix_make, matrix()>::build;

caors::meta::registry_builder builder;
auto status = builder.type<matrix>(caors::guid::literal("c27008ca-233a-405d-811d-8509dc983758"))
    .capability(matrix_capability::model<matrix>::make()).commit();
// 以下假定注册和冻结均成功。
auto registry = builder.build().value();
auto type = registry.resolve<matrix>();
auto capability = type.capability<matrix_capability>();
auto created = capability.create();
auto made = capability.make();

matrix value{};
auto host = caors::meta::any_ref::from(type, &value);
auto view = host.capability<matrix_capability, caors::meta::cap::access::read_write>();
if (view) view->set(1, 1, 42);
```

使用 dispatch 宏声明约定后，调用 `C::model<T>::make()` 生成绑定，再传给类型 Builder 的 `capability(...)`。要求写入的成员通过可写视图访问。

实例查询 `host.capability<C>()` 默认只读。Proxy 保留约定声明的成员名，只读视图调用需要可写宿主的成员时，
跳过调用并返回默认值（`void` 直接返回）。需要写入时显式请求 `cap::access::read_write` 并检查绑定结果。
显式命名生成的视图时使用 `C::view_type<A>`。

`CAORS_META_DEF_TYPE_DISPATCH(dispatch_type, member_name)` 定义类型级 dispatch。`add_type_convention`
会把同名静态成员函数接到类型级 facade 上，适合 `create()`、固定形状、类型级配置查询这类不需要绑定实例的能力。
如果类型级函数来自全局函数或自由函数，使用
`CAORS_META_DEF_FREE_TYPE_DISPATCH(dispatch_type, facade_method, function_pointer)`，第三个参数通常写
`&function_name`，生成的 facade 方法名由第二个参数决定。底层也提供
`caors::meta::cap::proxy::free_function_dispatch<&function_name>` 作为函数来源扩展点，但它本身不生成具名 facade
方法，普通用户优先使用宏。
当前版本不处理重载自动选择，遇到重载成员时仍需要后续更完整的 Proxy DSL 或显式 model。
手写协议同样使用完整 Binding 登记，可以携带针对每个注册类型的只读配置。

### 类型扩展数据

当前 `meta` 不再提供独立的 type extension 存储和 `extension_view<T...>` 查询。类型级模块数据统一走：

- capability：需要通过 `meta::type` 或 `meta::any_ref` 查询并提供行为时使用，可注册 owned data；
- metadata：只表达工具、编辑器提示、配置标签等轻量只读信息时使用；
- 模块自己的索引：需要批量扫描、热重载替换或复杂生命周期时由上层模块管理。

这样可以避免 type extension 与 capability data 重复表达“给类型挂一份动态数据”。模块间的服务发现由宿主协议管理。

映射和集合 通过绑定后的视图同步访问元素。支持迭代的绑定也可以直接使用范围 for。自定义适配和借用规则见[属性与方法参考](meta-properties-and-methods.md)。

## 线程安全边界

宿主在启动期集中注册。`registry::init()` 执行延迟注册并校验，`registry::freeze()` 显式结束写入。使用 `registry_builder` 时，`build()` 完成冻结并将注册代所有权移交给返回的 `registry_ref`。

冻结前查询与写入通过 Registry 互斥锁同步。冻结时先校验并完成索引，再发布只读状态。冻结后的查询直接读取本代索引。宿主负责独立构建并切换新一代，保留旧视图所借用的注册代。

## 与对象和反射的关系

全局 `meta::registry` 是共享元数据层：

- 对象类型通过普通类型注册声明继承和可选工厂。需要动态创建实例的宿主通过已注册类型的 `create()` 创建拥有值。[对象类型 API](objects.md#对象类型-api)
- 属性和方法直接保存在 meta 类型记录关联的数据中，并通过 `meta::type` / `meta::property` / `meta::method` 对外查询；
  `meta::type` / `meta::property` 是兼容视图。
- 记录授权与属性注解随类型一起提交。用 `type.metadata().find<serialization::record>()` 查询记录策略，用 `property.metadata().find<serialization::field>()` 查询显式字段选项。指针要求所属注册代存活。

这样对象、反射和序列化的全局注册入口不需要重复处理重名、重复 GUID、不一致类型描述和父类型缺失。
属性、方法、capability 和常规序列化 schema 查询应通过 `meta::type` 返回稳定只读视图。

## 当前已实现能力

- `type_id`：运行期类型标识。
- `guid`：稳定类型标识。
- `string_name`：运行期 interned 名称，定义在 `caors/core/string_name.h`。
- `meta::resolve<T>()`：查询 C++ 类型视图；未注册类型也可返回有效视图。
- `meta::find<T>()`：查询已注册 C++ 类型；未注册类型返回空视图。
- `meta::type::registered()`：判断类型视图是否带有稳定注册数据。
- `meta::id_of<T>()`：查询 C++ 类型的运行期类型 id；类型不要求已经显式注册。
- `meta::id()`：根据已注册类型名查询运行期类型标识。
- `traits::type_name<T>`：基础 C++ 类型到 CAORS 类型名的默认映射。
- 内部静态 `type_record` 节点：布局、值操作、类型语义、内置 ops 和静态能力表，不属于公开 API。
- `meta::cap::wrapper_traits<T>`：声明包装形态、可空性和内部类型。[Traits 参考](traits.md#wrapper_traitst)
- `meta::cap::sequence_traits<T>` / `meta::cap::set_traits<T>` / `meta::cap::associative_traits<T>` / `meta::cap::pair_traits<T>` / `meta::cap::tuple_traits<T>` / `meta::cap::variant_traits<T>`：容器、二元组、tuple-like 和 variant-like 类型语义扩展点。
- `meta::type`：类型只读视图，注册数据可选。
- `registration::type_<T>("name")`：跨模块链式元类型注册入口；调用 `.commit()` 后发布类型数据。
- `registration::type_<T>("name")`：推荐的显式命名注册入口。
- `registration::enum_<T>("name")`：枚举类型注册入口；调用 `.commit()` 后发布枚举类型数据，注册后
  `meta::type::kind()` 为 `meta::type_kind::enumeration`。
- 枚举声明、别名、注解及按整数读写的接口见[枚举项的类型化 metadata](#枚举项的类型化-metadata)。
- `registration::type_<T>(name).parent<Base>()`：保存 C++ 父类型关系和安全 upcast 回调。
- `registration::type_<T>(name).factory()` 或 `.factory(construct, destroy)` 登记无参工厂及其销毁策略。
- `registration::type_<T>(name).constructor<Args...>()` 登记原生构造签名，可通过 `type.constructions()` 枚举，用 `type.create(arguments)` 调用。

- `meta::registry`：全局 meta 类型注册、按 id/name/guid 或 C++ 类型查询、继承关系判断和 capability / metadata 挂载。
- `meta::any` 独占原生对象，`any_ref` 借用对象，可持久化数据树使用 `core::value`。
- `meta::run_registrations()`：执行已收集的延迟元数据注册函数。
- `meta::init_registry()`：执行延迟元数据注册函数并校验注册表；默认策略下不会阻止后续注册。
- `meta::freeze_registry()`：执行延迟元数据注册函数、校验并冻结全局 registry primary 写入层。
- `meta::validate_registry()`：只校验注册表，不执行延迟注册函数。
- `CAORS_META_REGISTRATION(name)`：定义一个延迟注册函数，函数体需要返回 `caors::error`。
- `meta::get_registry()`：进程内全局元数据注册表。

相关测试位于 `tests/meta/` 和 `tests/core/`，测试组织规则见 [tests/README.md](../../tests/README.md)。
