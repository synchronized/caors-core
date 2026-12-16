<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 属性登记与读写

## 属性注册

推荐使用 `builder.type<T>(name)` 注册类型、属性和成员方法。builder 通过成员指针推导偏移、
属性类型和可写性，底层属性数据只保存在注册表内部，对外通过 `meta::property` 视图查询。

```cpp
struct actor {
  int id = 0;
  float health = 100.0F;
};

auto status = builder.type<actor>("game.actor")
    .property<&actor::id>("id")
    .property<&actor::health>("health")
    .commit();
if (status.failed())
  return;
```

使用成员函数指针绑定 getter 和 setter。只读属性只传 getter，例如 `.property<&actor::health>("health")`。下面是读写属性的登记方式。

```cpp
struct actor {
  int health() const { return health_; }
  void set_health(int value) { health_ = value; }

private:
  int health_ = 100;
};

auto status = builder.type<actor>("game.actor")
    .property<&actor::health, &actor::set_health>("health")
    .commit();
if (status.failed())
  return;
```

属性类型推导规则：

- 普通业务属性如果需要稳定名称、GUID、对象工厂、反射身份或多态序列化身份，应先通过
  `builder.type<Field>("name")` 显式注册。未注册属性不会拥有这些元信息，但只要能生成有效
  `meta::type`，仍可作为属性注册，并通过 `any_ref` 使用布局、值操作和运行期视图能力。
- 对内置基础类型和能由 traits 推导名称的结构类型，`property::get_type().name()` 会在没有 meta 注册时
  回退到默认显示名；这只是调试/展示名称，不等价于该类型已经注册到 meta。
- 容器、optional、pair、tuple 和 variant 等结构类型可以由 `meta::type` 能力描述，不要求每一种
  模板组合都显式注册到 meta。
- 如果属性类型满足 `meta::cap::sequence_traits<T>::enabled`，属性类型能力会同步记录元素类型语义。
  内置特化支持 `caors::vector<T>`、
  `std::vector<T, Allocator>`、`caors::list<T>`、`std::list<T, Allocator>`、`std::deque<T, Allocator>`、
  `std::array<T, N>` 和 `std::span<T, Extent>`。
- 如果属性类型满足 `meta::cap::set_traits<T>::is_set`，属性类型能力会同步记录元素类型语义。内置特化支持 `caors::unordered_set<T>`、
  `std::unordered_set<T, ...>` 和 `std::set<T, ...>`。
- 如果属性类型满足 `meta::cap::associative_traits<T>::is_associative`，属性类型能力会同步记录 key/value 类型语义。内置特化支持
  `caors::unordered_map<K, V>`、`std::unordered_map<K, V, ...>` 和 `std::map<K, V, ...>`。
- 如果属性类型满足 `meta::cap::pair_traits<T>::is_pair`，属性类型能力会同步记录 first/value 类型语义。
  内置特化支持 `std::pair<T, U>`。
- 如果属性类型满足 `meta::cap::tuple_traits<T>::is_tuple`，属性类型能力会同步记录每个元素类型语义。
  内置特化支持 `std::tuple<Ts...>`。
- 如果属性类型满足 `meta::cap::variant_traits<T>::is_variant`，属性类型能力会同步记录每个候选类型语义。
  内置特化支持 `std::variant<Ts...>`。
属性的原生类型由 `property.get_type()` 查询，Optional 的元素由 `cap::optional::facade_type::value_type()` 查询。

| 能力 | 在类型 Facade 上查询 |
| --- | --- |
| `cap::sequence` | `element_type()` |
| `cap::set` | `key_type()` |
| `cap::associative` | `key_type()` 和 `mapped_type()` |
| `cap::tuple`（含 pair） | `element_type(index)` |
| `cap::variant` | `alternative_type(index)` |

## 属性约束

编辑器或配置模块定义自己消费的属性注解。例如，编辑器可用 `editor_range` 描述滑条的范围：

```cpp
struct editor_range { int minimum, maximum; };

auto status = builder.type<texture_config>(caors::stable_type_id{texture_guid})
    .property<&texture_config::priority>("priority")(editor_range{1, 100})
    .commit();
if (status.failed())
  return;

auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
const auto property = registry.resolve<texture_config>().find_property("priority");
const auto* range = property.metadata().find<editor_range>();
```

示例中的 `registry` 来自 `builder.build()`。声明和扩展都按类型登记整条注解，每个属性只能登记一次同类型注解。
业务层负责校验写入值，成员初值或构造函数提供对象初值，存档字段的存在性由 `serialization::field::required` 表达。

## 读取副本与直接借用

读写拥有副本使用 `get_any()` 与 `try_set_any()`。需要解析文本时显式传入策略。

```cpp
auto id = reflected.find_property("id");
auto host = caors::meta::make_any_ref(reflected, instance);
caors::meta::property_write_options options{};
options.conversion_policy = caors::meta::argument_conversion_policy::string_parse;
id.try_set_any(host, caors::meta::make_any<caors::string>("42"), options);
```

带 options 的重载仍会先尝试默认写入；只有默认路径失败且 options 开启转换时，才进入字符串解析、
数值转换或自定义转换慢路径。`string_parse` 支持的目标类型与方法参数一致，但 `std::string_view`
只建议走精确匹配路径，避免把临时文本视图写入长期存活的属性。

也可以通过 `get_any()` 获取精确 C++ 运行期值拷贝：

```cpp
caors::any value = id.get_any(caors::meta::make_any_ref(reflected, instance));

if (const int* current = value.try_cast<const int>()) {
  // 使用 current 读取属性值。
}

value.try_set(7);
```

`get_any()` 返回的是属性值拷贝，修改该 `any` 不会自动修改原对象。`try_set_any()`
可以从同类型 `any` 显式写回属性：

```cpp
int source = 42;
id.try_set_any(caors::meta::make_any_ref(reflected, instance), caors::meta::make_any<int>(source));
```

如果只需要访问属性本体，或者属性不可拷贝，可以使用 `get_ref()` 获取运行期引用。传入
`const void*` 时返回只读引用，传入 `void*` 时返回可写引用：

```cpp
caors::any_ref ref = id.get_ref(caors::meta::make_any_ref(reflected, instance));

if (int* current = ref.try_cast<int>()) {
  *current = 7;
}

ref.try_set(9);
```

`any_ref` 不拥有对象，也不会延长属性所属对象生命周期。调用方必须保证原对象在引用使用期间仍然存活。
已持有属性声明类的准确子对象地址时，可以缓存 `meta::property`，直接调用 `field.get_ref_unchecked(&object)`。
此入口跳过宿主类型检查和继承转换。多继承时须先将派生类指针转换为属性声明类指针，传入错误地址可能导致未定义行为。
调用方须在借用期间保持宿主、注册代及登记代码有效。传入 `const void*` 取得只读引用，传入 `void*` 请求可写引用。
只有 setter 的属性不能据此获得可写引用。属性无效、成员宿主为空或不支持所请求的借用时返回空引用。

`get_ref(host)` 根据实例可写性返回只读或可写引用；只读实例始终返回只读引用。

`meta::property` 当前提供：

- `valid()`：判断视图是否仍有效。
- `name()` 返回属性名，`get_type()` 返回属性值的类型视图，保留所属注册代。
- `get_type().capability<C>()` 查询属性值类型的能力，例如通过 `cap::sequence` 的 `element_type()` 查询元素。
- `size()`、`alignment()` 和 `writable()` 分别查询属性类型大小、对齐和可写性。
- `offset()` 提供数据成员相对声明类的字节偏移。仅当宿主是可用 `T{}` 常量初始化且平凡可复制的标准布局聚合时计算，其他情况返回 0。首个成员的偏移也可能为 0，访问属性应使用属性接口。
- 配置校验、编辑器提示和导入管线通过 `metadata().find<T>()` 查询各自的属性注解。
- `try_get<T>()` / `try_set<T>()`：按静态类型读写属性。
- `get_any()` / `try_set_any()`：按精确 C++ 运行期 `any` 读写属性。
- 文本解析和自定义转换通过 `try_set_any` 的 `property_write_options` 启用。
- `get_ref(host)`：请求与宿主权限相同的属性借用。属性只读时通过 `get_ref(host.as_const())` 读取。
- 对多个同类型宿主重复访问同一字段时，可保存 `type.find_property(name)` 返回的 `property`，逐个调用 `property.bind(host)`。继承属性复用冻结索引中的基类转换路径；`property.permissions()` 可在绑定前查询类型级权限。注册代须活过句柄和位置，宿主须活过位置。
- 对声明了稳定引用协议的属性，可用 `field.get_ref(host).capability<meta::cap::identity_reference>()` 绑定只读视图。
- `meta::property` 不负责对象生命周期、对象身份解析或对象引用计数。对象关系、资源引用和其他领域语义
  应由 `objects`、`resources` 或序列化上下文中的 resolver 处理。
