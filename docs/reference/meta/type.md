<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 类型与可见成员

## meta::type

meta 类型记录由所属注册表内部保存，普通代码不直接构造或修改。对外查询统一返回
`meta::type`，它提供以下只读信息：

- `id`
- `name`
- `stable_id()`，返回 `caors::stable_type_id`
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
`builder.type<T>("name")` 链式 builder 在 `commit()` 时暂存完整声明，`build()` 成功发布后，
冻结后的 `type_record` 只供查询。已有 `meta::type` 视图引用稳定注册数据，重复提交同一类型会返回重复错误。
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
  int add_health(int value) { health += value; return health; }
};

auto status = builder.type<actor>("game.actor")
    .property<&actor::health>("health")
    .method<&actor::add_health>("add_health")
    .commit();
if (status.failed())
  return;

auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
caors::meta::type type = registry.resolve<actor>();
caors::meta::property health = type.find_property("health");
caors::meta::method add_health = type.find_method("add_health");
```

属性和方法直接接收宿主借用。用同代的宿主类型创建借用，例如 `make_any_ref(registry.resolve<T>(), object)`。
只读宿主可以读取属性和调用 const 成员函数。
查找继承成员时，描述符按注册的继承关系调整宿主地址。对象须活过调用和返回的借用。

属性副本通过 `get_any()` 和 `try_set_any()` 读写。方法以 `argument` 借用实参，返回 `invoke_result`。

```cpp
int delta = 5;
actor object;
auto host = caors::meta::make_any_ref(type, object);
auto result = type.invoke("add_health", host, delta);
if (const int* health = result.try_cast<const int>()) {
  // 读取调用后的生命值。
}
```

`find_method()` 返回按登记顺序的首个方法。需要匹配参数或校验唯一性时，使用[完整重载组](README.md) `find_overloads()`。
属性和方法的枚举、按名查询及 `invoke()` 默认包含可见的继承成员。只处理当前类型直接登记的成员时使用
`declared()`。例如，手动遍历基类的代码应使用 `declared().properties()`，避免重复处理继承属性。

```cpp
auto reflected = registry.resolve<player>();
auto inherited_id = reflected.find_property("id");
auto local_fields = reflected.declared().properties();
auto local_move = reflected.declared().find_overloads("move");
```

已注册的 `meta::type` 借用所属 Registry 的类型记录。保存视图时，调用方须同时保留这一代的所有者。
未注册类型仍可以作为 C++ 类型视图参与 value、反射字段和序列化内部调度。需要查询类型信息时使用
`meta::type`。

游戏侧通过 `resolve` 取得类型视图。

- `meta::resolve<T>()` 返回无注册代的原生类型视图，提供布局、原生操作和固有能力。
- 持有冻结代 `registry_ref r` 时，`r.resolve<T>()` 返回本代的类型视图，未登记的类型仍可使用固有能力。
  属性、方法、Metadata 和显式登记的 Codec 从该代读取。`r.resolve(id/stable_id/name)` 只查已登记记录，
  未命中返回空视图。`r.types()` 枚举这一代登记的类型，结果中的视图借用这一代。
- 已有运行期类型视图时，用 `r.resolve(source_type)` 换到目标代。已有对象借用时，用
  `meta::make_any_ref(r, source_ref)` 取得同一地址、同一读写权限的新借用。两个入口都只使用目标代的登记信息；
  目标代未登记时回退到原生描述。使用新借用期间须保持对象、目标注册代及其依赖的原生代码有效。

发布后可用 `registry_ref::resolve(id)` 检查登记结果。未登记时返回空视图。

`meta::type::scalar()` 暴露基础标量语义，覆盖 bool、字符、整数、浮点和常见字符串类型。
`std::int32_t` 与平台上的 32 位 `int` 如果是同一个 C++ 类型，会自然解析为同一个 type id；
`std::string` 和 `caors::string` 是不同 C++ 类型，但都报告为字符串标量。标量语义不等价于
显式 meta 注册，它只用于 value、序列化和工具层的默认类型擦除转换。

## 类型名称与注册

当 `int` 与 `std::int32_t` 同型时，`caors::declared_type_name<int>()` 返回 `"i32"`，详见[规范标量表](../traits.md#规范标量名称与持久身份)。业务类型可以声明默认名称，或在注册时提供名称。静态声明和注册代分别维护；按名称查找已登记类型时使用 `registry.resolve(name)`。[类型名称与稳定 GUID](../traits.md#类型名称与稳定-guid)

宿主提供持久身份时，使用以下入口。

```cpp
if (builder.type<actor>(caors::stable_type_id{*guid}, "game.actor").commit().failed())
  return;
```

如果类型需要表达 C++ 继承关系，推荐使用 类型化基类 注册：

```cpp
if (builder.type<player>("game.player").base<actor>().commit().failed())
  return;
```

`.base<actor>()` 同时记录基类身份和 `player* -> actor*` 的安全向上转换回调。

使用 `meta::registry_builder` 时，可以连续调用 `.base<Left>().base<Right>()` 登记多个公开、无歧义的直接基类。派生类型和基类可以按任意顺序提交。若 `build()` 时基类仍缺失，诊断为 `missing_base`，`target` 是派生类型，`related` 是缺失的直接基类。补交该基类即可重新构建。

`type.bases()` 按登记顺序返回直接基类视图。从每个视图的 `id()` 可取得其运行期类型标识。冻结时为每个可达基类保存地址转换路径，包括只有一条路径的虚基类。可用 `registry::is_a()` 查询继承关系，用 `registry::upcast()` 将派生对象的只读或可写地址调整到基类子对象。指向同一祖先的多条反射路径（含虚菱形）使冻结返回 `inconsistent_type`，诊断中的 `target` 和 `related` 分别标识派生类型和重复可达的祖先。

继承属性的名称须在派生类型的有效属性集合中唯一。查询继承方法时，派生声明遮蔽其祖先的同名方法组；若独立基类各自声明同名方法，从派生类型查询得到空方法组，调用方可从具体基类显式取得方法并传入派生对象。

如果类型需要表达 C++ 嵌套类型关系，先把 nested 类型作为独立 meta 类型注册，再在 owner 的 meta
段记录关系：

```cpp
struct outer {
  struct inner {};
  enum class kind { local };
};

if (builder.type<outer::inner>("game.outer.inner").commit().failed())
  return;
if (builder.type<outer::kind>("game.outer.kind").commit().failed())
  return;

auto status = builder.type<outer>("game.outer")
    .nested<outer::inner>("inner")
    .nested("kind", caors::type_id_of<outer::kind>())
    .commit();
if (status.failed())
  return;

auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
caors::meta::type outer_type = registry.resolve<outer>();
caors::meta::type inner_type = outer_type.find_nested("inner");
```

`nested_types()` 返回借用的 `nested_type_range`。按登记顺序遍历时，每项给出本地短名 `name` 和同一注册代的目标 `type`。范围只枚举本类型的声明，`at(i)` 越界时两者均为空。
`find_nested(name)` 按 owner 内部使用的短名查询。nested 目标须在构建前提交，否则 `build()` 返回
`meta::registration_errc::missing_type`。nested 关系不会把 owner 和 nested 类型合并成同一个生命周期单元，也不会隐式注册
nested 类型。

## meta::type、meta::property、meta::overloads 和 meta::method

`meta::type`、`meta::property`、`meta::overloads` 和 `meta::method`
是外部查询属性和方法信息的推荐入口。`type` 和 `module` 采用相同的查询规则。
`find_method(name)` 返回按登记顺序的首个 `meta::method`，调用该方法只检查当前签名。
`find_overloads(name)` 返回完整的 `meta::overloads`，可用 `single()` 要求唯一，或用 `resolve(args)` 按参数选择。
直接按名调用时，`type.invoke(name, host, ...)` 和 `module.invoke(name, ...)` 都会在整组中匹配。

```cpp
auto reflected = registry.resolve("game.actor");
auto field = reflected.find_property("health");

actor instance{};
field.try_set<float>(caors::meta::make_any_ref(reflected, instance), 75.0F);

auto damage = reflected.find_overloads("damage");
int amount = 10;
std::array<caors::meta::argument, 1> args{caors::meta::arg(caors::meta::make_any_ref(registry.resolve<int>(), amount))};
damage.invoke(caors::meta::make_any_ref(reflected, instance), args);
```

需要调用 `T&&` 参数时，借用仍然存活的可移动对象：

```cpp
int input = 42;
auto take = reflected.find_overloads("take").single();
std::array<caors::meta::argument, 1> args{
    caors::meta::argument::move(caors::meta::make_any_ref(registry.resolve<int>(), input)),
};
take.invoke(caors::meta::make_any_ref(reflected, instance), args);
```

`meta::type`、`meta::property`、`meta::overloads` 和 `meta::method` 借用所属 Registry 的记录。调用方应使注册代所有者覆盖这些视图及其借用结果的使用期。切换注册代后，已有视图继续读取原来的记录。

`meta::type` 当前提供：

- `valid()`：判断视图是否仍有效。
- `info()` / `id()` / `name()` / `stable_id()`：查询类型身份。
- `properties()` 返回 `property_range`，遍历可见属性。
- `find_property(name)` 按属性名查询，未命中时返回无效 `meta::property`。冻结注册表要求有效属性名唯一。
  查询使用 Meta 登记的属性名，存档字段名不参与查找。
- `methods()` 返回 `method_range`，每个元素为一个 `overloads`。同名重载在范围中占一个位置。
- `find_method(name)` 返回同名组中登记的第一项，未命中时返回无效 `meta::method`。
- `find_overloads(name)`：按方法名查询同名方法集合；未命中时返回无效 `meta::overloads`。
  冻结注册表按宿主与名称索引重载组，并保存到声明类型的地址转换路径。

使用属性范围时包含 `caors/meta/property.h`，使用方法范围时包含 `caors/meta/method.h`。
类型和模块都支持范围循环、`size()`、`empty()` 和有效位置的 `operator[]`。`at(i)` 越界返回无效句柄。
范围借用注册代中的记录，未冻结时重新分配成员存储会使已有范围失效。迭代器借用范围对象。

类型默认枚举可见成员。按直接基类的登记顺序逐支遍历，每支先列出祖先再列出派生类型，同一类型内保留登记顺序。
派生声明隐藏祖先的整组同名方法。独立分支的同名方法组不出现在派生类型的枚举结果中，按名查询也返回空组。
可从具体基类查询。属性和方法的 `get_declaring_type()` 返回直接声明该成员的类型，方法组可先用 `at(i)` 取得方法。
例如，`Player` 继承 `Actor` 声明的 `int health` 时，从 `Player` 查到的属性用 `get_declaring_type()` 得到 `Actor`，
用 `get_type()` 得到 `int`。模块全局成员和无效句柄的 `get_declaring_type()` 返回空视图。

`type.declared()` 借用同一注册代，支持上述五个接口和 `invoke()`，仅处理本类型直接登记的属性和方法。
