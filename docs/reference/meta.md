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
`sequence`。适配者在对应能力目录提供强类型 Traits，通过 `model<C, Traits>`
生成绑定。注册表可为同一协议整体覆盖固有绑定。其余内置能力的迁移范围见
[Meta 设计](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/plans/foundation/meta.md)。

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

## 持久类型身份

包含 `caors/identity/stable_type_id.h` 即可使用 `caors::stable_type_id`。旧 Meta 头和限定名转发到同一类型。
默认构造得到 nil，表示未指定。用 `caors::declared_stable_type_id<T>()` 读取[类型声明](traits.md)，
或显式构造并传入宿主指定的类型 GUID。复制和比较无需分配。
`std::hash` 用于进程内容器，持久化使用 `value()` 取得原 GUID。

`registry_builder::stable_type<T>(id, name)` 沿用现有注册冲突检查。
`type::stable_id()` 读取已登记或原生声明的身份，`registry_ref::resolve(id)`
在当前代查找，空值或未命中返回空视图。重命名时保留同一声明，跨代必须重新绑定。
原生 type_id、对象实例 GUID、版本和契约指纹各自独立。

为兼容既有记录和离线消费者，`value_record::type`、`schema_record::type`、
`record_revision::type` 仍保存 GUID，在反射边界显式转换。历史归档不改写。
引入 `caors/serialization/cap/codec/stable_type_id.h` 并通过
`builder.extend<stable_type_id>().capability(serialization::cap::codec::of<stable_type_id>()).commit()`
登记后，冻结计划按 GUID 标量保存身份，保留 nil，读取不隐式加载模块。
见[独立进程读写](../../tests/installed_package/consumer/stable_type_id.cpp)。

## 身份引用

`caors/meta/cap/identity_reference.h` 提供单 GUID 引用协议。领域适配声明宿主类型、
具有共享原生身份的域标记类型、声明目标类型及强类型读写函数。通过
`model<identity_reference, Traits>::make()` 生成绑定，使用 Registry Builder 显式登记。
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
- 用 `meta::registry&` 显式指定注册目标。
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

- `caors/identity/type_id.h` 提供进程内的 `type_id`。
- `caors/identity/compiler_type_name.h` 提供编译期类型名称查询。
- `caors/identity/guid.h`：`guid` 稳定类型标识。
- `caors/identity/type_name.h` 和 `caors/identity/stable_type_id.h` 提供类型名称与持久类型身份的独立声明。
- 各能力目录（如 `caors/meta/cap/sequence/traits.h`）提供对应容器的 traits 主模板。
- `caors/meta/type.h`：`meta::type` 只读类型视图和类型语义枚举。
- `caors/meta/construction.h`：`meta::construction` 表示已登记的构造或工厂签名，可通过其 `invoke()` 调用。
- `caors/meta/resolve.h`：`meta::resolve<T>()`，以及在指定注册表中解析原生类型的重载。
- `caors/meta/registration.h`：`meta::registration::type_<T>(registry, name)` 和 `meta::registration::enum_<T>(registry, name)` 跨模块注册入口。
- `caors/meta/property.h`、`caors/meta/method.h`：属性和成员方法只读视图。
- `caors/meta/registration/type_builder.h`：普通类型的属性、方法、能力和元数据注册。
- `caors/meta/cap/contract.h` 和 `caors/meta/cap/info.h` 提供能力身份与可选稳定描述。Proxy 协议生成器位于 `caors/meta/cap/proxy.h`。
- `caors/meta/cap/facade_base.h`：提供类型级协议句柄和宿主绑定。
- `caors/meta/cap/scalar.h` 提供标量类型查询和实例读写视图。
- `caors/core/storage_ops.h` 定义对象存储操作，`caors/meta/native_type_ops.h` 定义原生值初始化与赋值操作。
- `caors/meta/value.h`：`meta::any`、`meta::any_ref`、运行期容器 view 和
  相关值接口的聚合头。
- `caors/meta/cap/intrinsic_traits.h`：STL/CAORS 类型的默认 traits 特化。
- `caors/meta/registry.h`：`meta::registry`、注册错误状态和注册 helper。

## 核心概念

### string_name

Meta 注册使用 `string_name::intern(text)` 保存名称，按文本查找已有类型、属性和方法使用 `string_name::find(text)`。查找未登记的文本不会扩大进程驻留池。名称的所有权、排序以及跨 DLL 使用约束见[驻留名称参考](core.md#string_name)。

### type_id

`type_id` 是单一 CAORS Runtime 内递增的运行期类型编号，零表示无效。Identity 和 Meta 共享同一类型编号表。通过 `<caors/identity/type_id.h>` 的 `caors::type_id_of<T>()` 可直接取得编号，无须先登记反射信息。
查询忽略顶层 cv/ref，保留指针目标和模板实参的限定符。`void` 返回无效编号。

普通类型的编号属于当前二进制映像的本次加载。同一类型跨翻译单元共用一个槽位，实际卸载后重新加载会获得新的私有编号。两个插件可以在同一注册表登记各自的同名 C++ 类型，注册名称仍须各自唯一。

```cpp
caors::meta::registration::type_<player>(registry, "game.player");
caors::type_id id = caors::type_id_of<player>();
```

类型注册后，也可以通过名称查询当前进程内的运行期 id：

```cpp
caors::meta::registry_builder builder;
builder.type<player>({}, "game.player").commit();
auto registry = builder.build().value();
caors::type_id id = registry.resolve("game.player").id();
```

`type_id` 适合当前进程内的运行期查找，不适合作为序列化长期稳定 ID。需要长期稳定身份时使用
`guid`。

共同业务类型和自定义能力在首次查询前绑定宿主签发的键。Runtime 提供基础标量、GUID、驻留名称和底座内建协议的身份；具体容器类型按普通类型处理。插件与宿主须使用一致的类型定义、工具链、ABI 并共享同一 Runtime。[插件绑定示例](../guides/plugin-integration.md#共享原生类型)

已知 C++ 类型时可用 `registry.find_type<T>()` 查询；持有 CAORS 运行期编号时可用 `registry.find_type(id)` 查询。

### 稳定类型 GUID

稳定类型身份直接使用定义在 `caors/identity/guid.h` 的 `caors::guid`。它用于序列化、存档、资源引用和插件边界等需要长期稳定识别类型的场景。

```cpp
auto guid = caors::guid::parse("5ed39a97-7b20-4d87-86ac-e62a4a615b10");
caors::meta::registration::type_<player>(registry, "game.player")
    .guid(*guid);
```

需要注意：

- 未显式传入时，`meta::type::guid()` 为 nil。
- `guid` 不应由 `type_id`、`string_name` 的运行期 entry 或哈希值派生。
- 修改类型名不应自动修改 `guid`，否则旧数据无法稳定识别类型。

### meta::type

meta 类型记录由所属注册表内部保存，普通代码不直接构造或修改。对外查询统一返回
`meta::type`，它提供以下只读信息：

- `id`
- `name`
- `guid`
- `size`
- `alignment`
- `bases()`（已登记的直接基类）
- `is_object`

`meta::type` 是当前类型系统的公共视图。`meta::resolve<T>()` 和 `caors::type_id_of<T>()`
可以为未显式注册的 C++ 类型返回有效类型视图和运行期 `type_id`。
`size()` / `alignment()`、默认构造、复制、析构和赋值能力也通过这个视图查询。
`is_object()` 表示该类型是否是已注册 `meta::object` 或其派生类型；对象生命周期和工厂入口仍由
`objects` 模块提供。
`registry.resolve(type_id_of<T>())` 查询该代已发布的记录，未登记时返回空视图。属性、父类、元数据和显式能力绑定均来自该记录。
`meta::registration::type_<T>(registry, "name")` 链式 builder 在 `commit()` 时一次性发布完整类型数据；发布后的
`type_data` 不再通过 builder 修改。已有 `meta::type` 视图引用稳定注册数据，重复提交同一类型会返回重复错误。
属性和成员方法也挂在同一份类型数据上，应在同一次注册提交前通过构建器直接登记。

已知 C++ 类型时，`caors::compiler_type_name<T>()` 返回对静态签名文本的借用，保留传入类型的 cv/ref 和数组维度。它可以在编译期使用。拼写可能随工具链和 ABI 改变。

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

caors::meta::registration::type_<actor>(registry, "game.actor")
    .property("health", &actor::health)
    .method("add_health", &actor::add_health)
    .commit();

caors::meta::type type = registry.find_type<actor>();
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
auto inherited_id = registry.find_type<player>().find_property(
    "id", caors::meta::member_search::include_bases);
```

已注册的 `meta::type` 借用所属 Registry 的类型记录。保存视图时，调用方须同时保留这一代的所有者。
未注册类型仍可以作为 C++ 类型视图参与 value、反射字段和序列化内部调度。需要查询类型信息时使用
`meta::type`。

游戏侧通过 `resolve` 取得类型视图。

- `meta::resolve<T>()` 返回无注册代的原生类型视图，提供布局、原生操作和固有能力。
- 持有冻结代 `registry_ref r` 时，`r.resolve<T>()` 返回本代的类型视图，未登记的类型仍可使用固有能力。
  属性、方法、Metadata 和显式登记的 Codec 从该代读取。`r.resolve(id/guid/name)` 只查已登记记录，
  未命中返回空视图。`r.types()` 枚举这一代登记的类型，结果中的视图借用这一代。
- 已有运行期类型视图时，用 `r.resolve(source_type)` 换到目标代。已有对象借用时，用
  `meta::make_any_ref(r, source_ref)` 取得同一地址、同一读写权限的新借用。两个入口都只使用目标代的登记信息；
  目标代未登记时回退到原生描述。使用新借用期间须保持对象、目标注册代及其依赖的原生代码有效。

注册代码可用 `registry.find_type<T>()` 或 `registry.find_type(id/guid/name)` 检查登记结果。未登记时返回空视图。

`meta::type::scalar()` 暴露基础标量语义，覆盖 bool、字符、整数、浮点和常见字符串类型。
`std::int32_t` 与平台上的 32 位 `int` 如果是同一个 C++ 类型，会自然解析为同一个 type id；
`std::string` 和 `caors::string` 是不同 C++ 类型，但都报告为字符串标量。标量语义不等价于
显式 meta 注册，它只用于 value、序列化和工具层的默认类型擦除转换。

### 显式注册表

登记类型和查询登记记录时显式传入注册表。同一个 C++ 类型可以在两个注册表中独立登记。

```cpp
caors::meta::registry registry;
caors::meta::registration::type_<actor>(registry, "game.actor").commit();
auto type = registry.find_type<actor>();
```

`meta::resolve<T>(registry)` 为尚未登记的类型生成属于该注册表的原生视图；无参 `resolve<T>()` 返回无注册代的原生视图。

### 类型名称与注册

`caors::declared_type_name<int>()` 返回 `"int"`。业务类型可以声明默认名称，或在注册时提供名称。静态声明和注册代分别维护；按名称查找已登记类型时使用 `registry.resolve(name)`。[类型名称与稳定 GUID](traits.md#类型名称与稳定-guid)

也可以使用 RTTR 风格入口：

```cpp
caors::meta::registration::type_<actor>(registry, "game.actor")
    .guid(*guid)
    .commit();
```

如果类型需要表达 C++ 继承关系，推荐使用 typed parent 注册：

```cpp
caors::meta::registration::type_<player>(registry, "game.player")
    .parent<actor>()
    .commit();
```

`.parent<actor>()` 同时记录父类型身份和 `player* -> actor*` 的安全向上转换回调。`.parent(type_id)` 仅登记类型关系。

使用 `meta::registry_builder` 时，可以连续调用 `.base<Left>().base<Right>()` 登记多个公开、无歧义的直接基类。派生类型和基类可以按任意顺序提交。若 `build()` 时基类仍缺失，诊断为 `missing_parent`，`target` 是派生类型，`related` 是缺失的直接基类。补交该基类即可重新构建。

`type.bases()` 按登记顺序返回直接基类视图。从每个视图的 `id()` 可取得其运行期类型标识。冻结为每个可达基类保存地址转换路径，包括只有一条路径的虚基类。指向同一祖先的多条反射路径（含虚菱形）使冻结返回 `inconsistent_type`，诊断中的 `target` 和 `related` 分别标识派生类型和重复可达的祖先。

继承属性的名称须在派生类型的有效属性集合中唯一。查询继承方法时，派生声明遮蔽其祖先的同名方法组；若独立基类各自声明同名方法，从派生类型查询得到空方法组，调用方可从具体基类显式取得方法并传入派生对象。

如果类型需要表达 C++ 嵌套类型关系，先把 nested 类型作为独立 meta 类型注册，再在 owner 的 meta
段记录关系：

```cpp
struct outer {
  struct inner {};
  enum class kind { local };
};

caors::meta::registration::type_<outer::inner>(registry, "game.outer.inner").commit();
caors::meta::registration::enum_<outer::kind>(registry, "game.outer.kind").commit();

caors::meta::registration::type_<outer>(registry, "game.outer")
    .nested<outer::inner>("inner")
    .nested("kind", registry.find_type<outer::kind>())
    .commit();

caors::meta::type outer_type = registry.find_type<outer>();
caors::meta::type inner_type = outer_type.find_nested("inner");
```

`nested_types()` 返回借用的 `nested_type_range`。按登记顺序遍历时，每项给出本地短名 `name` 和同一注册代的目标 `type`。范围只枚举本类型的声明，`at(i)` 越界时两者均为空。
`find_nested(name)` 按 owner 内部使用的短名查询。nested 目标必须已经注册，否则提交返回
`meta::registration_errc::missing_type`。nested 关系不会把 owner 和 nested 类型合并成同一个生命周期单元，也不会隐式注册
nested 类型。

### 构造与工厂

宿主可以为运行期对象登记接收结果资源的工厂。

```cpp
void* construct_player(caors::memory_resource* resource);
void destroy_player(caors::memory_resource* resource, void* value) noexcept;

caors::meta::registration::type_<player>(registry, "game.player")
    .guid(player_guid)
    .parent<actor>()
    .factory(&construct_player, &destroy_player)
    .commit();
```

`.constructor<>()` 登记可反射调用的无参构造。使用 `.factory(construct, destroy)` 时，`destroy` 必须按 `construct` 的分配方式释放对象。
需要原生值初始化时，调用 `meta::make_any(std::allocator_arg, resource, type)`。反射构造与工厂有各自的登记来源，两者都通过选中的签名调用。

需要按参数创建实例时，可以登记构造签名：

```cpp
struct actor {
  explicit actor(int health) : health(health) {}
  int health = 0;
};

caors::meta::registration::type_<actor>(registry, "game.actor")
    .constructor<int>()
    .commit();
```

`constructor<Args...>()` 使用 `std::span<const meta::argument>` 参数列表做精确匹配：参数数量必须一致，
参数类型必须和 `Args...` 去 cv/ref 后一致；非 const 左值引用参数要求通过 `caors::arg(ref)`
传入可写引用。
按来源和实参选择签名，再调用该签名。以下函数接收宿主选择的来源，既可用于 `construction_source::constructor`，也可用于 `construction_source::factory`。

```cpp
caors::result<caors::meta::any> instantiate(caors::meta::type type,
                                           caors::meta::construction_source source,
                                           std::span<const caors::meta::argument> args,
                                           caors::memory_resource* resource) {
  const auto signature = type.constructions().match(source, args);
  if (!signature)
    return caors::unexpected{caors::error{caors::meta::registration_errc::invalid_argument}};
  return signature.value().invoke(type, args, resource);
}
```

查询返回 `meta::construction_match_result`。与方法重载一样，用 `kind()` 读取匹配结果。构造按指定来源精确匹配类型与引用权限，唯一命中返回 `match_kind::exact`，无匹配返回 `none`，多个匹配返回 `ambiguous`。仅在成功后调用 `value()` 取得借用句柄。调用前会重新校验目标和实参；冻结注册代要求参数类型来自同一代。只有实际调用才可能消费通过 `move_arg` 指定的右值。工厂返回的错误透传给调用方。

`meta::resolve<T>()` 取得无注册代的原生视图。`registry.resolve<T>()` 优先使用本代记录，未登记时返回绑定到本代的原生视图。按 ID、名称或 GUID 查询只匹配本代已登记的记录。
普通业务类型仍应通过 `caors::meta::registration::type_<T>(registry, "name")` 显式注册，通过同一构建器登记属性、类型化元数据和能力，再调用 `commit()` 发布。

### 普通入口：facade 和 view

普通业务代码优先使用公开 facade，而不是直接操作内部 `type_data` 或 raw ops：

- 类型查询使用 `meta::resolve<T>()` 或冻结代上的 `registry_ref::resolve`。
- 类型级顺序容器查询使用 `type.capability<meta::cap::sequence>()`，通过 Facade 读取元素描述和定长信息。
- 实例级查询使用 `ref.capability<meta::cap::sequence>()`，成功时通过 `view->at(i)` 访问元素位置。
- 跨 meta / object 的高层访问优先使用 `meta::type`、`meta::any_ref` 和对象模块自己的
  `objects::*` 入口。
- 公开 capability facade 不直接暴露 `void*`。需要返回未知类型值时使用 `meta::any`，
  需要引用已有对象时使用 `meta::any_ref` 或绑定后的 `*_view`；`void*` 只用于底层
  `*_ops`、model 和 `meta::detail` helper。


### 分层边界：type_data、registry、capability

当前 meta 层按公共 API、注册表和能力三类边界分工：

- `meta::type` 是统一类型视图。调用方通过 `meta::resolve<T>()`、冻结代上的 `registry_ref::resolve` 和
  `meta::type::capability<C>()` 查询类型身份、注册数据和能力。
- `meta::registry` 是注册后元数据和模块数据索引。只有显式 `meta::registration::type_<T>(registry, "name")` 注册后的类型，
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

### 内部结构：type_data 和 ops

每种原生对象类型共享一份静态描述，保存 ID、布局、存储和赋值操作、固有能力及包装关系。原生名称优先使用静态声明，容器或指针还可以根据组成类型生成默认名称。原生 GUID 读取独立的静态声明。注册记录借用这个描述，持有本代的属性、方法和显式能力绑定。描述符内部统一通过 `resolve_name(proposed)` 处理注册名与原生默认名，缓存只保存原生默认名。
显式注册名称或 GUID 与对应的静态声明冲突时，提交返回 `meta::registration_errc::inconsistent_type`。组合名称只作为默认值，例如可以在一个注册代把 `std::vector<int>` 登记为 `game.scores`，该代按 `game.scores` 查找，无上下文的 `meta::resolve<std::vector<int>>().name()` 仍返回 `std.vector<int>`。

省略注册名且类型缺少声明名、组合名时，`builder.type<T>(guid)` 和 `builder.extend<T>()` 使用去除顶层 cv/ref 后的编译器名称。其拼写来自 `caors::compiler_type_name<std::remove_cvref_t<T>>()`。
registry 重复遇到同一 `type_id` 时还会逐项比较布局、值操作可用性、类型语义和
固有能力的协议 ID 及绑定可用性；模型不同返回 `meta::registration_errc::inconsistent_type_model`，一致模型保持
`meta::registration_errc::duplicate_id` 语义。
通过 `type.capability<C>()` 查询协议。原生布局通过 `type.size()` 和 `type.alignment()` 查询。

- `type.storage_ops()` 借用 `caors::storage_ops`，提供析构、可选的复制构造与无异常搬迁。析构可能抛异常的类型仍可通过 `any_ref` 借用，其存储表为空。
- `type.native_ops()` 借用 `meta::native_type_ops`。值初始化在未初始化的目标存储上构造对象，复制赋值和移动赋值作用于已有对象。各操作按类型支持情况提供。
- `meta::any` 通过 Core 存储管理自身构造的对象。满足大小、对齐和无异常搬迁要求的小对象内联存放，其余对象使用内存资源分配。显式复制可指定目标资源。使用自定义资源工厂创建的对象由对应的释放回调销毁。

序列的批量遍历、替换由选中的 `cap::sequence` 绑定提供。带 GUID 的整批替换还须匹配 `cap::sequence_identity`。
`cap::associative` 与 `cap::set` 分别提供符合自身键策略的查重和替换操作。冻结 Plan 在编译时取得这些操作。
覆盖标准绑定的元素映射、键视图或类型配置后，原模型的批量操作自动失效；适配器可以在绑定上提供自己的选择函数。
手工装配绑定时，`data.select_bulk(binding)` 可返回本绑定的操作表，或返回空指针表示不提供。映射和集合的整批恢复需要同时提供 `first_duplicate` 与 `replace`，前者使用目标容器的键等价规则，返回首个冲突下标或键数。身份序列的 `data.select_replace(sequence, identity)` 还接收位置绑定，只有两者描述同一组元素时才应返回安装函数。自定义表及其回调应活过借用该绑定的注册代。调用方和共享库须用同一版能力头文件重新编译。

`meta/detail/type/descriptor_model.h` 从 C++ 类型生成原生描述。`meta/detail/type_data.h` 定义注册代拥有的记录。`meta::type` 同时借用原生描述、可选注册记录及所属注册表。保留跨调用使用的注册代视图时，调用方须持有对应的 `registry_ref`。

#### 能力协议与绑定

- Contract 声明 `ops_type` 和 `facade_type`。需要额外配置时声明 `data_type`，需要绑定实例时声明 `view_type<Access>`。
- `cap::binding<C>` 把函数表和配置作为整体保存。`type.capability<C>()` 取得 Facade，`ref.capability<C>()` 取得绑定到宿主的只读 View。
- 内置协议由 `cap::model<C, Traits>::make()` 生成绑定。Proxy 生成的外部协议提供 `C::model<T>::make()`。两者都可通过类型 Builder 显式登记。

类型可以同时拥有多种能力。用 `type.capability<C>()` 分别查询，Optional 的元素类型由 `cap::optional` 描述。

二元组和 tuple-like 类型通过 `meta::cap::tuple` 的绑定视图访问。元素类型在宿主所属注册表中解析，函数表由 Meta 内部管理。

内置类型描述按固定的协议集合生成固有绑定。外部模块通过 `builder.type<T>(guid).capability<C>(binding).commit()` 向目标注册代安装扩展。该代绑定整体优先；其他注册代仍使用各自的绑定。协议标识 `meta::cap::contract_id<C>()` 直接返回 `type_id_of<C>()`。模块通过内建协议或已显式绑定的共同 Contract 类型查询，多个协议可复用同一函数表类型。诊断名称、稳定 GUID 和版本可通过 `meta::cap::contract_traits<C>` 定义，使用 `meta::cap::contract_info_of<C>()` 读取。

序列元素、映射键值、元组元素和变体分支各自由对应能力描述。关联类型在宿主的注册代中解析。属性保存声明类型的视图，因此容器和包装类型无需
自身注册为 meta 类型。未注册类型不会拥有反射属性、对象工厂或序列化 Schema 元数据；如果
类型声明了静态名称或 GUID，`type.name()` 和 `type.guid()` 可以分别读取。
无静态名称的未注册业务类型名称为空，但仍可通过属性、`any` / `any_ref` 或嵌套容器元素携带的
`meta::type` 使用布局、值操作和运行期视图能力。

meta 不会因为存在 `caors::type_name_traits<T>` 就在运行期隐式创建业务类型。需要稳定名称、GUID、对象工厂、
反射属性列表或多态序列化身份的 C++ 类型仍应通过 `meta::registration::type_<T>(registry, "name")` 显式注册。

### meta::registry

`meta::registry` 由宿主持有。它直接管理 meta 类型记录，并在同一个 `type_id` 下保存属性、方法、对象、序列化等元数据。应用在启动时创建实例并传给注册函数。

```cpp
caors::meta::registry registry;
caors::error result = caors::meta::registration::type_<actor>(registry, "game.actor").commit();
```

注册表只面向 C++ 类型。脚本或动态类型不应直接写入当前注册表，后续应放到独立系统，再由上层 resolver
统一查询。每个 Registry 只追加类型，重复提交由注册校验报告错误。模块向宿主传入的候选 Registry 显式注册。冻结后的属性、方法和能力与本代一起存活。

registry 使用边界：

- 用 registry：需要全局稳定查询、按名称或 GUID 查找、跨模块 capability 查询、父类型关系、对象工厂、
  反射属性列表、序列化属性配置或多态构造。
- 不用 registry：只需要当前 C++ 类型的布局、构造/析构、容器视图、枚举转换、
  静态 capability 或 `any` / `any_ref` 的局部值访问。
- 模块注册入口应接收已经存在的 `meta::type`，或者由调用方先显式 `meta::registration::type_<T>(registry, "name")` 注册业务
  类型。序列化等模块不应为了挂载 capability data 隐式创建业务类型注册记录。
- `meta::resolve<T>()` 始终返回原生视图。在 `registry_ref` 上调用 `resolve(type_id_of<T>())` 可判断本代是否登记了该类型。
- `registry.find_type<T>()` 只查询已注册 C++ 类型；未注册类型返回空视图。
- `registry.find_type(name)` 和 `registry.find_type(guid)` 只查询已注册类型；未注册类型视图没有稳定 name/guid
  索引。
- registry 写入推荐集中在启动期、模块加载期或测试初始化阶段，完成后调用 `registry.freeze()` 校验并冻结；
  进入业务主循环和工作线程后只做只读查询。
- `meta::detail::*` 的 registry 写入入口只服务内部实现和专项 detail 测试。业务代码应通过
  `meta::registration::type_<T>(registry)` / `meta::registration::enum_<T>(registry, name)` / `registry_builder::module()` 这类公开注册入口写入数据。

宿主显式调用各模块的注册函数，处理每次登记的错误，最后调用 `registry.freeze()` 进入只读阶段。示例见[类型注册指南](../guides/type-registration.md#显式初始化)。

`registry_options::internal_resource` 提供 Registry 的长期存储，资源须覆盖整个 Registry 的寿命。

属性/方法查询返回的容器属于调用方结果域；方法匹配、默认参数补全和内建转换使用调用选项中的 scratch
资源，为空时使用线程局部临时资源。同步调用结束后 scratch 会回滚，任何返回的 `meta::any`、参数值或
异步状态都不得引用其中的数据。

注册表维护几类索引和类型记录：

- `type_id -> 内部 meta 类型记录`：运行期主索引，保存注册记录、父类转换、
  属性、方法、enum 值、metadata 和 capability。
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

caors::meta::registration::type_<actor>(registry, "game.actor")
    .property("id", &actor::id, caors::serialization::field{})
    .metadata(caors::serialization::record{})
    .commit();
```

### meta::module

模块属于单个注册代。同名模块在构建期间可追加属性和函数；冻结后，模块视图借用该代，旧构建器不能继续写入。
类的 `static` 成员变量和 `static` 成员函数也按同一套 global 入口注册到 module 上；它们不属于某个
`meta::type` 的成员属性或成员方法，调用时不需要传入 instance。

module 的公开注册 API 只保留 `property()` 和 `function()`。底层 `module_data`、`property_data` 和
`method_data` 是内部存储结构，不作为普通扩展入口使用。

```cpp
int version = 1;

int add(int left, int right) {
  return left + right;
}

int offset = 10;

caors::meta::registry_builder builder;
builder.module("game")
    .property("version", &version)
    .function("add", &add)
    .function("add_offset", [offset](int value) { return value + offset; });

auto registry = builder.build().value();
caors::meta::module game = registry.find_module("game");
caors::meta::property version_property = game.find_property("version");
caors::meta::overload_set add_function = game.find_method("add");

version_property.try_set_any(caors::meta::make_any<int>(2));

int left = 1;
int right = 2;
std::array<caors::argument, 2> args{
    caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), left)),
    caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), right)),
};
caors::meta::invoke_result sum = add_function.invoke(args);
```

module 和 class 的边界：

- `meta::registration::type_<T>(registry, name)`：注册 C++ 类型、成员属性、成员方法、父类型、factory 和类型级 capability。
- `builder.module(name)`：注册全局/静态属性和全局/静态函数，查询时通过 module 名称进入。
- `builder.module(name).function(name, callable)` 支持函数指针、静态成员函数指针、唯一
  `operator()` 签名的 lambda 和函数对象。带捕获 lambda 会由 module method 持有；泛型 lambda
  或重载 `operator()` 的函数对象需要先包装成唯一签名。
- module 上的 `property::get_any()`、`property::get_any()`、`property::get_ref()`、`property::try_set_any()`
  和 `property::try_set_any()` 不接收对象地址。
- module 上的 `method::invoke(args)` 和 `overload_set::invoke(args)` 不接收对象地址；成员方法使用
  `invoke(object, args)`。
- 调用结果统一使用 `meta::invoke_result` 表达，可以区分调用失败、`void` 成功、拥有值返回和引用返回。

### 属性约束

编辑器或配置模块定义自己消费的属性注解。例如，编辑器可用 `editor_range` 描述滑条的范围：

```cpp
struct editor_range { int minimum, maximum; };

builder.type<texture_config>(texture_guid)
    .property<&texture_config::priority>("priority")(editor_range{1, 100})
    .commit();

const auto property = registry.resolve<texture_config>().find_property("priority");
const auto* range = property.metadata().find<editor_range>();
```

示例中的 `registry` 来自 `builder.build()`。声明和扩展都按类型登记整条注解，每个属性只能登记一次同类型注解。
业务层负责校验写入值，成员初值或构造函数提供对象初值，存档字段的存在性由 `serialization::field::required` 表达。

### metadata

类型、属性、方法和枚举项通过 `metadata()` 返回只读的 `meta::metadata_set`。使用
`type.metadata().find<M>()`、`property.metadata().find<M>()` 或 `entry->metadata().find<M>()` 查询原生注解。
缺少注解时返回空指针，查到的指针借用所属注册代。

使用 `registry_builder` 时，`.metadata(M{...})` 将注解登记到类型，`.property<&T::member>("name")(M{...})`
将其登记到指定属性。代理按声明下标定位，追加其他属性后仍可给先前的属性添加注解。单独保存代理时，
须先保存其所属的类型构建器，并在提交前使用。原有的 `.property<&T::member>("name", M{...})` 也可使用。
同一目标重复登记同一归一化类型会使整个类型提交返回 `registration_errc::duplicate_component`。
类型构建器的 `.emplace_metadata<M>(args...)` 可直接构造不可移动的注解。

`builder.type<T>(guid)` 返回的候选只在 `commit()` 成功时被消耗。提交期间若抛出
`std::bad_alloc`，已有声明和属性、枚举项等代理仍然有效，可在原候选上继续添加声明并重新提交。
若名称或 GUID 与已登记类型冲突，应更正名称或 GUID 并创建新的候选。

多个模块可以向同一个 `registry_builder` 提交独立扩展。例如，序列化模块先提供 Codec，
游戏模块随后提供稳定身份和属性，两次提交也可以交换顺序。

```cpp
auto codec = caors::serialization::cap::codec::of<player, player_codec>();
if (auto status = builder.extend<player>().capability(std::move(codec)).commit(); status.failed())
  return status;
return builder.type<player>(player_guid).property<&player::health>("health").commit();
```

`extend<T>().metadata(M{...})` 添加类型注解，`.property("health", M{...})` 给 T 直接声明的属性添加注解。
仅扩展类型注解或能力时，也可以由扩展创建原生类型的注册记录。跨提交的冲突在 `build()` 时报告，
`.error()` 给出错误码 `cause`、目标类型、属性名和发生冲突的注解或协议 ID。
`extension` 是本次扩展按提交顺序的零基下标，`previous_extension` 指出已有键来自哪次扩展；
键来自正式声明时后者为空。缺少属性声明时可补交类型后重试，重复键需要在新的构建器中更正。

`.constructor<Args...>()(M{...})` 和 `.factory<&fn>()(M{...})` 将注解登记到具体构造签名或工厂。
`type.constructions()` 返回借用范围，按登记顺序从记录生成签名句柄。可用 `auto ctor = type.constructions().front();` 按值保存已登记的构造入口；句柄只占一个指针，注解由注册表持有。调用方须保证原注册代和原生模块有效；传入另一代的同类型会返回 `invalid_argument`。每项可用 `source()`、`parameters()` 和
`metadata().find<M>()` 查询。不同签名可各自登记同类型注解。相同参数类型和传递方式的构造函数、
同一个工厂或同一签名上的重复注解会使整份类型提交失败。调用签名时须持有并传入其所属注册代。

固定含义的注解由使用它的模块声明。以下分类和显示名都保存文本，查询时由类型区分。
对同一个目标重复登记 `category` 会得到 `duplicate_component`。有动态键需求的模块可以把自己的字典作为一条注解登记。

```cpp
struct category { caors::string text; };
struct display_name { caors::string text; };
struct scriptable {};

auto declaration = builder.type<actor>(actor_guid);
declaration.metadata(category{"gameplay"})
    .property<&actor::health>("health")(display_name{"Health"})
    .method<&actor::damage>("damage")(scriptable{});
if (auto status = declaration.commit(); status.failed()) return status;
auto registry = builder.build().value();
const auto* group = registry.resolve<actor>().metadata().find<category>();
```

### 枚举项的类型化 metadata

`registry_builder` 和 `meta::registration::enum_<T>(registry, name)` 都支持在 `.value(name, value)` 后用括号登记注解。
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
反射属性和方法参数按名称解析时都接受同值别名。手工提供的绑定须声明 `data.underlying_type` 和与规范数值一致的 `data.is_signed`，使用 `model` 时由模型填充。

类型名称与 GUID 表达类型身份。注解的使用方定义其语义，例如配置校验器读取属性约束，序列化 Plan 读取记录和字段策略。

## 高级扩展

### 自定义 capability

外部扩展定义自己的 Contract，把操作和可选配置组成 `cap::binding<C>`，通过类型 Builder 提交。类型查询与实例绑定复用所属注册代选定的同一份 Binding。描述性数据通过 `metadata().find<T>()` 查询。

类型级 facade 可以再绑定到具体实例：

```cpp
std::vector<int> values{1, 2, 3};

auto sequence = caors::meta::resolve<std::vector<int>>().capability<caors::meta::cap::sequence>();
auto view = sequence.bind(caors::meta::make_any_ref(values));
```

自定义协议用 Contract 声明 `ops_type` 和 `facade_type`。纯类型级协议可直接在 `meta::cap::facade_base<C>` 的派生类上提供查询。需要访问对象时，再声明 `template <meta::cap::access A> using view_type`，并让视图继承 `meta::cap::view_base<C, A>`。将函数表和可选配置作为一份 `meta::cap::binding<C>` 登记。`type.capability<C>()` 取得类型句柄，`ref.capability<C>()` 绑定只读视图，写入须显式请求 `cap::access::read_write`。[创建器与矩阵示例](../../tests/meta/capability/capability_test.cpp)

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
    caors::meta::cap::proxy::builder::add_convention<matrix_rows, std::size_t() noexcept>::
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
auto host = caors::meta::make_any_ref(type, value);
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
方法，普通用户优先使用宏。扩展模板可以通过约定的 `dispatch_type` 取得分派类型，通过 `convention_ops::slot_type<I>` 取得第 I 个槽位的类型。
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

宿主在启动期集中注册。`registry::freeze()` 校验并结束写入。使用 `registry_builder` 时，`build()` 完成冻结并将注册代所有权移交给返回的 `registry_ref`。

冻结前查询与写入通过 Registry 互斥锁同步。冻结时先校验并完成索引，再发布只读状态。冻结后的查询直接读取本代索引。宿主负责独立构建并切换新一代，保留旧视图所借用的注册代。

## 与对象和反射的关系

宿主持有的 `meta::registry` 是共享元数据层：

- 对象类型通过普通类型注册声明继承和可选工厂。需要动态创建实例的宿主选择已登记的工厂签名并调用 `invoke()` 创建拥有值。[对象类型 API](objects.md#对象类型-api)
- 属性和方法直接保存在 meta 类型记录关联的数据中，并通过 `meta::type` / `meta::property` / `meta::method` 对外查询；
  `meta::type` / `meta::property` 是兼容视图。
- 记录授权与属性注解随类型一起提交。用 `type.metadata().find<serialization::record>()` 查询记录策略，用 `property.metadata().find<serialization::field>()` 查询显式字段选项。指针要求所属注册代存活。

这样对象、反射和序列化的注册入口不需要重复处理重名、重复 GUID、不一致类型描述和父类型缺失。
属性、方法、capability 和常规序列化 schema 查询应通过 `meta::type` 返回稳定只读视图。

## 当前已实现能力

- `type_id`：运行期类型标识。
- `guid`：稳定类型标识。
- `string_name`：运行期 interned 名称，定义在 `caors/core/string_name.h`。
- `meta::resolve<T>()`：查询 C++ 类型视图；未注册类型也可返回有效视图。
- `registry.find_type<T>()`：查询已注册 C++ 类型；未注册类型返回空视图。
- `registry.resolve(type.id())` 查询该代是否登记了这个运行期 ID。
- `caors::type_id_of<T>()`：查询 C++ 类型的运行期类型 id；类型不要求已经显式注册。
- `registry.resolve(name).id()`：根据本代登记的名称查询运行期类型标识。
- `caors::type_name_traits<T>`：基础 C++ 类型到 CAORS 类型名的默认映射。
- 内部 `type_descriptor` 保存布局、值操作、包装关系和固有能力。
- `meta::cap::sequence_traits<T>` / `meta::cap::set_traits<T>` / `meta::cap::associative_traits<T>` / `meta::cap::pair_traits<T>` / `meta::cap::tuple_traits<T>` / `meta::cap::variant_traits<T>`：容器、二元组、tuple-like 和 variant-like 类型语义扩展点。
- `meta::type`：类型只读视图，注册数据可选。
- `meta::registration::type_<T>(registry, "name")`：跨模块链式元类型注册入口；调用 `.commit()` 后发布类型数据。
- `meta::registration::type_<T>(registry, "name")`：推荐的显式命名注册入口。
- `meta::registration::enum_<T>(registry, "name")`：枚举类型注册入口；调用 `.commit()` 后发布枚举类型数据，可通过 `type.capability<meta::cap::enumeration>()` 查询枚举能力。
- 枚举声明、别名、注解及按整数读写的接口见[枚举项的类型化 metadata](#枚举项的类型化-metadata)。
- `meta::registration::type_<T>(registry, name).parent<Base>()`：保存 C++ 父类型关系和安全 upcast 回调。
- `meta::registration::type_<T>(registry, name).factory(construct, destroy)` 登记由指定资源分配对象的工厂及配对的销毁回调。
- `meta::registration::type_<T>(registry, name).constructor<Args...>()` 登记原生构造签名，可通过 `type.constructions()` 枚举，用选中签名的 `invoke(type, arguments)` 调用。

- `meta::registry`：在指定注册表内登记类型、按 id/name/guid 或 C++ 类型查询、继承关系判断和 capability / metadata 挂载。
- `meta::any` 独占原生对象，`any_ref` 借用对象，可持久化数据树使用 `caors::value`。
- `registry.validate()` 校验当前数据，可以继续向未冻结的注册表追加登记。
- `registry.freeze()` 校验并冻结当前注册表。

相关测试位于 `tests/meta/` 和 `tests/core/`，测试组织规则见 [tests/README.md](../../tests/README.md)。
