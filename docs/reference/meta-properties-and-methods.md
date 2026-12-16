<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Meta 属性与方法

本文档说明 CAORS meta 属性和成员方法能力的当前设计边界。属性和成员方法元信息统一保存在
`meta` 类型记录里，由 `meta::registry` 管理；项目不再提供独立 `caors::reflection` 模块，
也暂不提供独立属性系统或代码生成。

## 设计目标

属性/方法第一阶段解决几件事：

- 直接使用 `meta::type`、`type_id` 和 `stable_type_id` 表达类型身份。
- 在 `meta::registry` 的类型记录上保存属性和成员方法数据。
- 通过 RTTR 风格 builder 描述属性和成员方法。
- 游戏通过冻结代的 `registry_ref::resolve` 按类型 ID、名称或稳定 GUID 查询已登记的类型。
- 类型、属性和方法视图借用其所属注册代。
- 从已注册的类型查询属性或方法时，字段值、直接借用的引用、方法签名和返回值都使用声明所属的注册代。实参匹配与调用使用同一代解析转换目标，包括按名称解析枚举和查询自定义转换目标。
- 提供属性基础读写入口和运行期值拷贝。
- 提供 getter / setter 属性、只读 getter 属性和成员方法基础调用入口。
- 提供同名成员方法重载集合，并按运行期 `argument` 参数精确匹配唯一重载。
- 提供 module 级全局属性和全局函数入口；静态成员变量和静态成员函数也按 module 级入口注册。
- 保持属性和方法视图为通用 meta 能力；对象指针、资源引用等领域专用访问放在对应模块适配层。

当前不会包含：

- 独立于 `meta::property` 的另一套属性系统。
- 隐式类型转换和复杂类型转换规则。
- lambda 或函数对象直接注册为 module 函数。
- 自动代码扫描或代码生成。
- 动态多态类型记录和复杂类型转换规则。

## 核心概念

### 命名空间

属性和方法的主类型位于 `caors::meta` 命名空间，例如 `meta::property`、`meta::method` 和
`meta::type`。属性和方法是 `meta::type` 的一部分，不再通过 `caors::reflection`
命名空间访问。

### 属性注册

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


### 方法注册

`builder.type<T>(name)` 也可以注册成员函数指针：

```cpp
struct actor {
  int health = 100;

  void damage(int amount) { health -= amount; }
  int score() const { return health * 2; }
};

auto status = builder.type<actor>("game.actor")
    .property<&actor::health>("health")
    .method<&actor::damage>("damage")
    .method<&actor::score>("score")
    .commit();
if (status.failed())
  return;
```

使用 `meta::registry_builder` 时，`.method<&actor::damage>("damage")` 返回该声明的代理。
方法选项由 `caors/meta/registration/method_options.h` 提供。可以将选项和类型化注解写在同一对括号中，例如：

```cpp
struct editor_action {};
caors::meta::registry_builder builder;
auto registration = builder.type<actor>(caors::stable_type_id{caors::guid::literal("34395c0b-cb4a-452d-859b-8e7b1fd7c88f")});
auto damage = registration.method<&actor::damage>("damage");
registration.method<&actor::score>("score");
damage(caors::meta::registration::parameter_name("amount"), editor_action{});
auto status = registration.commit();
```

同名重载各自保存注解，通过具体 `method` 的 `metadata().find<T>()` 查询。若 C++ 函数名有重载，
可用 `static_cast<成员函数指针类型>(&T::fn)` 选择具体签名。`parameter_name` 与 `default_argument`
只作用于选中的重载。重复签名、同一重载的重复注解或无效参数选项都会使本次类型提交失败。

当前方法能力的边界：

- 只支持成员函数指针，包括 `const` 成员函数。
- 参数通过 `std::span<const caors::meta::argument>` 传入，类型必须和注册时的方法参数精确匹配。
- `argument::try_cast<const T>()` 读取实参，`try_cast<T>()` 请求可写地址。类型不匹配或权限不足返回 `nullptr`。
  `const argument` 保留原实参的写权限。
- 已有 `any_ref` 需要通过 `caors::arg(ref)` 包装成 `argument`；非 const 左值引用参数要求底层引用可写。
- 右值引用参数需要显式使用 `meta::move_arg(...)`，避免反射调用隐式 move 外部对象。
- 非 const 成员函数只能通过可写对象指针调用；`const` 对象只能调用 `const` 成员函数。
- `invoke()` 返回 `meta::invoke_result`，可以区分调用失败、`void` 成功、拥有值返回和
  `any_ref` 引用返回。`T&` / `const T&` 返回值会保留为引用，调用方必须保证原对象生命周期覆盖引用使用期。
  按值返回的对象由结果独占，支持在最终地址构造不可移动类型。
- 按名同步调用可见成员方法可写 `type.invoke("update", host, dt)`；模块函数可写 `module.invoke("distance", a, b)`。成员调用包含 `caors/meta/method.h`，模块调用包含 `caors/meta/module.h`。两者返回 `invoke_result`，使用精确的位置实参匹配。原生实参按目标注册代借用，已有反射借用保留原注册代和权限。
- 可写右值在选定方法后才允许被消费。只读右值返回参数不匹配。只要传入原生右值或临时拥有值，选中的引用返回方法会在执行前以 `unsupported_return_value` 失败。传入左值或显式借用时，调用方须保证引用结果的来源持续有效。
- 同名成员方法保存为 `meta::overloads`，可以通过 `resolve(args)` 按参数列表匹配唯一重载，也可以直接调用
  `overloads::invoke(...)`。
- 调用校验失败时可查询 `invoke_result::failure_reason()`。启用异常时，原生方法抛出的异常经 `method::invoke` 和重载组的 `invoke` 原样传播。
- 需要区分匹配失败原因时使用 `overloads::match(args, options)`。返回的 `method_match_result`
  可以区分未匹配、精确匹配、转换匹配和歧义匹配；旧 `resolve()` 仍保持只返回唯一匹配方法视图。
- 反射签名用 `parameter` 表示形参，一次调用提供的值用 `argument` 表示实参。例如，登记 `spawn(int count)` 时用 `parameter_name("count")` 命名形参；调用时用 `narg("count", amount)` 把变量 `amount` 作为命名实参传入。
  默认按位置匹配。启用 `argument_match_options::allow_named_arguments` 后，按已登记的形参名重排实参。
- `default_argument(value)` 从最右侧形参开始向左登记默认实参，由方法声明持有。默认要求实参数量与形参数量相同。
  启用 `argument_match_options::allow_default_arguments` 后，位置调用和命名调用均可按方法所属注册代只读借用默认值，补齐省略的实参。
  传入另一代创建的 `any` 后，来源注册表可在登记完成后释放。若该值使用了显式内存资源，资源须活过默认值。
- 自由函数、静态函数、唯一 `operator()` 签名的 lambda 和函数对象不挂到 `meta::type` 上；它们通过
  `builder.module(name).function(...)` 注册为 module 级函数，调用时不需要传入 instance。
- `argument_match_options::conversion_policy` 默认是 `exact_only`。显式设置为 `numeric_safe` 时，
  方法匹配允许安全数值 widening，例如 `int -> long long`、`unsigned int -> unsigned long long`、
  `float -> double`，以及能完整表示来源整数精度的整数到浮点转换；窄化、浮点到整数、
  有符号到无符号、可能丢失取值范围的转换和字符串解析都不会隐式发生。
- 显式设置为 `string_parse` 时，方法匹配允许把 `caors::string`、`caors::string_name` 或
  `std::string_view` 解析为布尔、整数、浮点、`caors::string_name`、`caors::string`、`std::string`、
  `guid` 和枚举值。枚举优先按已注册枚举项名称匹配，未命中时再按底层整数文本解析。
  解析要求完整消费输入。文本格式错误、溢出或非有限浮点值都视为参数不匹配。启用异常时，解析文本和准备匹配所需临时内存产生的分配异常传播给调用方。该策略不包含
  `numeric_safe` 的数值 widening。
- 重载解析先比较所有可用候选的精确匹配与转换匹配，精确匹配优先。对于同级候选，可写左值优先绑定到同类型的可写引用，显式右值优先绑定到右值引用。命名参数按调用方提供的名称比较。
- 调用成员方法时，只读宿主只能调用 const 方法，可写宿主优先非 const 方法。仅提供参数的 `match` 和 `resolve` 没有宿主权限信息。如果两个候选各有优势，或完全同级，则报告歧义。登记顺序不会改变结果。
- `argument_match_options::allow_custom_conversions` 默认关闭。开启后，匹配会查询来源类型注册的
  `meta::cap::argument_conversion` capability；匹配只用 `can_convert(target)` 判断候选。选定方法后，调用对每个需要自定义转换的实参执行一次 `convert`。如果具体值转换失败或结果属于其他注册代，调用返回 `argument_mismatch`，原生方法不会执行。
- 转换产生的临时值由本次调用持有，生命周期覆盖本次 `invoke()` 调用。
  `argument_match_options::scratch_resource` 可显式指定参数补全、重排和内建转换使用的临时资源；
  为空时使用当前线程临时资源。传入 `caors::arena_resource` 时，调用入口会建立嵌套作用域，并在临时对象
  完成析构后统一回滚；返回的 `invoke_result` 不引用该临时资源。
- 暂不支持泛型/重载 lambda 自动签名选择。

```cpp
struct actor {
  int add(int left, int right) { return left + right; }
};

auto status = builder.type<actor>("game.actor")
    .method<&actor::add>("add")(caors::meta::registration::parameter_name("left"),
            caors::meta::registration::parameter_name("right"),
            caors::meta::registration::default_argument(8))
    .commit();
if (status.failed())
  return;

auto registry = builder.build().value();
actor instance{};
int left = 5;
std::array<caors::meta::named_argument, 1> args{
    caors::meta::narg("left", caors::meta::make_any_ref(registry.resolve<int>(), left)),
};

caors::meta::argument_match_options options{};
options.allow_default_arguments = true;
options.allow_named_arguments = true;
options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;

auto reflected = registry.resolve<actor>();
auto result = reflected.find_overloads("add")
                  .invoke(caors::meta::make_any_ref(reflected, instance), args, options);
```


顺序容器识别通过 `meta::cap::sequence_traits<T>` 扩展。traits 需要提供元素类型、类型名前缀和基础元素访问函数：

```cpp
namespace caors::meta::cap {

template <typename T>
struct sequence_traits<my_sequence<T>> {
  using value_type = my_sequence<T>;
  static constexpr bool enabled = true;
  using element_type = T;

  static constexpr std::string_view type_name_prefix() noexcept { return "my.sequence"; }
  static std::size_t size(const my_sequence<T>& value) noexcept;
  static const element_type* element(const my_sequence<T>& value, std::size_t index) noexcept;
  // 可选。只有返回可写元素指针才提供直接写入能力。
  static element_type* element(my_sequence<T>& value, std::size_t index) noexcept;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static bool insert(my_sequence<T>& value, std::size_t index, T& candidate);
  static bool erase(my_sequence<T>& value, std::size_t index);
  static bool move(my_sequence<T>& value, std::size_t from, std::size_t to);
};

}
```

结构操作按需提供，`move` 的目标下标表示移动完成后的位置。拥有元素且覆盖完整状态的适配器可以声明上述两个标记，供持久化计划判断资格。
内置适配已覆盖 `std::vector<T>`、`caors::vector<T>`、`std::list<T>`、`caors::list<T>`、
`std::forward_list<T>`、`std::deque<T>` 和 `std::array<T, N>`。`std::array<T, N>` 的类型名包含固定长度，例如
`std.array<int,3>`；读入时只有 `size == N` 才会成功。`std::span<T>` 是借用视图，
类型名为 `std.span<T>`；固定长度 `std::span<T, N>` 的类型名为 `std.span<T,N>`。两者默认只用于
反射访问和序列化写出；调用方在序列化 context 中显式允许缓冲区写入后，可将等长数组事务式读入可写 span，
任一元素失败时保持原缓冲区不变。`std::span<const T>` 始终禁止读回。

集合容器识别通过 `meta::cap::set_traits<T>` 扩展。集合只有元素，没有 mapped value；序列化层会按数组读写，
反序列化时遇到重复元素会返回失败：

```cpp
namespace caors::meta::cap {

template <typename T>
struct set_traits<my_set<T>> {
  using value_type = my_set<T>;
  using element_type = T;
  using key_type = T;
  static constexpr bool is_set = true;
  static constexpr bool enabled = true;
  static constexpr std::string_view type_name_prefix() noexcept { return "my.set"; }
  static std::size_t size(const value_type&);
  static bool contains(const value_type&, const T&);
  template <typename Visitor> static bool visit(const value_type&, Visitor&&);
  static bool insert_unique(value_type&, const T&);
  static bool erase(value_type&, const T&);
};

}
```

关联容器识别通过 `meta::cap::associative_traits<T>` 扩展。traits 用于描述 key/value 类型、生成容器类型名，
并为通用 serialization codec 提供遍历和插入入口：

```cpp
namespace caors::meta::cap {

template <typename K, typename V>
struct associative_traits<my_map<K, V>> {
  using value_type = my_map<K, V>;
  using key_type = K;
  using mapped_type = V;
  static constexpr bool is_associative = true;
  static constexpr bool enabled = true;
  static constexpr std::string_view type_name_prefix() noexcept { return "my.map"; }
  static std::size_t size(const value_type&);
  static bool contains(const value_type&, const K&);
  static const V* find(const value_type&, const K&);
  static V* find(value_type&, const K&);
  template <typename Visitor> static bool visit(const value_type&, Visitor&&);
  static bool insert_unique(value_type&, const K&, V&);
  static bool erase(value_type&, const K&);
};

}
```

二元组识别通过 `meta::cap::pair_traits<T>` 扩展。traits 用于描述 first/second 类型、生成类型名，并给
`cap::tuple_view` 和序列化层提供访问入口：

```cpp
namespace caors::meta::cap {

template <typename A, typename B>
struct pair_traits<my_pair<A, B>> {
  static constexpr bool is_pair = true;
  using first_type = A;
  using second_type = B;

  static constexpr std::string_view type_name_prefix() noexcept { return "my.pair"; }
  static const first_type* first(const my_pair<A, B>& value) noexcept;
  static first_type* first(my_pair<A, B>& value) noexcept;
  static const second_type* second(const my_pair<A, B>& value) noexcept;
  static second_type* second(my_pair<A, B>& value) noexcept;
};

}
```

`std::pair<T, U>` 与 `std::tuple<Ts...>` 共用 `meta::cap::tuple`。类型级 `size()`、`element_type(i)` 可在绑定宿主前查询；绑定后的 `at(i)` 借用真实元素，越界返回无效引用。只读宿主的所有位置只读，可写宿主仍遵守各元素的 const 限制。零元组可正常绑定。

旧序列化器将 pair 按二元素数组 `[first, second]` 序列化；反序列化时数组长度必须为 2。

tuple-like 类型识别通过 `meta::cap::tuple_traits<T>` 扩展。traits 用于描述元素数量、元素类型、生成类型名，并给
`tuple_view` 和序列化层提供按下标访问入口：

```cpp
namespace caors::meta::cap {

template <typename... Ts>
struct tuple_traits<my_tuple<Ts...>> {
  static constexpr bool is_tuple = true;
  static constexpr std::size_t size = sizeof...(Ts);

  template <std::size_t Index>
  using element_type = /* 第 Index 个元素类型 */;

  static constexpr std::string_view type_name_prefix() noexcept { return "my.tuple"; }

  template <std::size_t Index>
  static const element_type<Index>* element(const my_tuple<Ts...>& value) noexcept;

  template <std::size_t Index>
  static element_type<Index>* element(my_tuple<Ts...>& value) noexcept;
};

}
```

内置适配已覆盖 `std::tuple<Ts...>`。旧序列化器将 tuple 按数组 `[v0, v1, ...]` 序列化；反序列化时数组长度必须等于 tuple 元素数量。

variant-like 类型识别通过 `meta::cap::variant_traits<T>` 扩展。traits 用于描述候选类型、生成类型名，并给
`cap::variant_view` 和序列化层提供当前候选访问与切换入口：

```cpp
namespace caors::meta::cap {

template <typename... Ts>
struct variant_traits<my_variant<Ts...>> {
  using value_type = my_variant<Ts...>;
  static constexpr bool enabled = true;
  static constexpr bool is_variant = true;
  static constexpr std::size_t size = sizeof...(Ts);

  template <std::size_t Index>
  using alternative_type = /* 第 Index 个候选类型 */;

  static constexpr std::string_view type_name_prefix() noexcept { return "my.variant"; }
  static std::size_t index(const my_variant<Ts...>& value) noexcept;

  template <std::size_t Index>
  static const alternative_type<Index>* alternative(const my_variant<Ts...>& value) noexcept;

  template <std::size_t Index>
  static alternative_type<Index>* alternative(my_variant<Ts...>& value) noexcept;

  template <std::size_t Index>
  static bool install(my_variant<Ts...>& value, alternative_type<Index>& candidate);
};

}
```

内置适配已覆盖 `std::variant<Ts...>`。variant 默认按 tagged union 数组 `[index, value]` 序列化；
反序列化时数组长度必须等于 2，`index` 必须落在候选类型范围内。切换分支时，读取器通过构造上下文或默认构造创建候选，完整解码后再安装。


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

### any

`any` 是运行期 C++ 类型值拷贝，保存运行期类型 id、对象拷贝和内部 `meta::type` 视图。
静态 `type_descriptor`通过 layout、value ops、type semantics 和固定运行期能力集合记录大小、对齐、默认构造、复制、析构、
赋值和可创建的运行期视图；如果值来自只按 `type_id` 构造的已注册业务类型，则会回退到同一 `type_id`
的 meta 类型信息。
它不引用原对象，因此可以安全地脱离属性所属对象生命周期使用。

`any` 当前提供：

- `valid()`：判断值是否有效。
- `get_type()`：查询运行期类型身份；需要 id 或名称时读取 `id()` / `name()`。
- `matches_type<T>()`：判断是否匹配指定 C++ 类型。
- `try_cast<const T>()` 获取只读指针，可写拥有者可用 `try_cast<T>()` 获取可写指针。
- `try_set<T>()`：从同类型 C++ 值写入当前 `any`。
- `try_set(any)`：从同类型运行期值写入当前 `any`。
- `capability<meta::cap::sequence>()` 返回只读序列视图的绑定结果。
- `capability<meta::cap::set>()` 返回只读视图的绑定结果。
- `capability<meta::cap::associative>()` 返回只读视图的绑定结果。

第一版 `any` 只支持可拷贝类型；不可拷贝属性调用 `get_any()` 会返回无效 `any`。

### any_ref

`any_ref` 借用可写对象，`const_any_ref` 借用只读对象。两种句柄都保存对象地址和 `meta::type`。
它不拥有对象，不复制对象，也不析构对象，适合零拷贝访问属性和不可拷贝属性。
`meta::make_any_ref(object)` 可借用未登记的原生类型，显式传入类型时会校验类型 ID、大小和对齐。

`any_ref` 当前提供：

- `valid()`：判断引用是否有效。
- `writable()`：判断是否允许通过该引用写入。
- `get_type()`：查询运行期类型身份；需要 id 或名称时读取 `id()` / `name()`。
- `matches_type<T>()`：判断是否匹配指定 C++ 类型。
- `try_cast<const T>()` 获取只读指针，`try_cast<T>()` 保留句柄授予的权限。类型不匹配时返回 `nullptr`。
  `const any_ref` 仍可写入被借用的对象，`const_any_ref` 始终返回只读指针。
- `try_set<T>()` / `try_set(any)` / `try_set(any_ref)`：从同类型值或引用写入当前引用指向的对象。
- `capability<meta::cap::sequence>()` 返回只读序列视图的绑定结果。
- `capability<meta::cap::set>()` 返回只读视图的绑定结果。
- `capability<meta::cap::associative>()` 返回只读视图的绑定结果。

### meta::type、meta::property、meta::overloads 和 meta::method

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
  这里的名称只使用 meta 注册属性名；序列化 schema 的 `serialized_name` 或 legacy name
  不会作为 `find_property()` 别名。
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
从旧 API 迁移时，原先显式查询基类的调用去掉第二个参数；需要保持原来仅查询本地成员的调用改用 `declared()`。
使用动态库时请同步重新编译调用方，属性和方法范围的布局已变化。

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

`meta::method` 当前提供：

- `valid()`：判断视图是否仍有效。
- `name()`：查询方法名。
- `get_return_type()`：查询返回值类型；`void` 返回值返回无效 `meta::type`。
- `return_kind()` 区分声明的 `void_value`、`value`、`reference` 和 `const_reference`。无效方法返回 `failed`。
- `parameters()` 以只读范围返回声明顺序上的参数，与 `construction::parameters()` 使用相同的描述类型。每项的 `native` 是原生类型 ID，`mode` 是传递方式。无效或无参方法返回空范围。
- `parameter_count()` 返回参数个数。`get_parameter_type(i)` 在方法所属注册表中解析第 `i` 个参数的类型，越界返回 `std::nullopt`。
- `get_parameter_name()`：查询已注册参数名；未注册参数名或下标越界返回空名称。
- `default_argument_count()`：查询已注册的尾部默认参数数量。
- `const_method()`：判断是否是 `const` 成员函数。
- 脚本导出和编辑器命令通过 `metadata().find<T>()` 查询各自的方法注解。
- `matches_arguments(args, options)`：按参数列表检查该具体方法是否可调用。
- `invoke(instance, args, options)`：在实例上调用成员方法，并返回 `meta::invoke_result`。
- `invoke(args, options)`：调用全局函数，并返回 `meta::invoke_result`。
- `try_invoke<T>()`：调用方法并按指定类型读取返回值。
- `args` 使用 `span<const meta::argument>`；已有 `any_ref` 需要先通过 `caors::arg(ref)` 包装成参数。
- 命名调用使用 `span<const meta::named_argument>`，并且必须显式开启
  `argument_match_options::allow_named_arguments`。

`meta::invoke_result` 当前提供：

- `succeeded()` / `operator bool()`：判断调用是否成功。`void` 成功也会返回 true。
- `kind()`：返回 `failed`、`void_value`、`value`、`reference` 或 `const_reference`。
- `failure_reason()`：调用失败时返回 `invalid_method`、`invalid_object`、`const_violation`、
  `argument_mismatch`、`ambiguous_overload`、`invocation_failed` 或
  `unsupported_return_value`；成功结果返回 `none`。`unsupported_return_value` 用于拒绝可能引用本次调用临时值的返回；原生方法尚未执行。
- `value()`：按结果对象的只读性返回拥有值的可写或只读引用。
- `ref()` 读取可写引用返回，`const_ref()` 只读访问两种引用返回。
- `try_cast<const T>()` 读取拥有值或任一种引用。可写结果上的 `try_cast<T>()` 请求可写地址，
  若方法返回 `const T&` 则返回 `nullptr`。`const invoke_result` 只提供只读指针。
  访问拥有值时须保留结果对象，访问引用时须保持原对象存活。

`meta::overloads` 当前提供：

- `valid()`：判断同名方法集合是否有效。
- `name()`：查询方法名。
- 可直接用 `for (auto method : type.find_overloads("move"))` 按登记顺序遍历，也可用 `methods()` 获取重载范围。
- `size()`、`empty()` 查询候选数量和空状态。`at(i)` 越界时返回无效方法。未命中的重载组为空。
- 直接遍历重载组的迭代器可独立于组句柄使用，须保持注册代和原生模块存活。使用 `methods()` 返回的范围时，须同时保持该范围存活。
- `single()`：只有一个重载时返回该 `meta::method`；存在多个重载时返回无效视图。
  调用方要求名称唯一时可用 `type.find_overloads("update").single()`。需要按实参选择时使用重载组的 `match(args)` 或 `invoke(host, args)`。
  `at(0)` 只表示登记顺序中的第一项，不参与参数匹配或歧义检查。
- `match(args, options)`：返回结构化 `meta::method_match_result`，区分未匹配、精确匹配、转换匹配和歧义匹配。
- `resolve(args, options)`：按参数列表匹配唯一重载；没有匹配或匹配不唯一时返回无效视图。开启默认参数或
  命名参数后，如果多个重载都能匹配，也会返回无效视图。
- `invoke(instance, args, options)`：先解析唯一成员方法重载，再调用具体方法，并保留完整调用结果语义。
- `invoke(args, options)`：调用全局函数重载，并保留完整调用结果语义。

类型级 `cap::sequence_facade` 提供 `element_type()`、`fixed_extent()`、`resizable()` 和 `reorderable()`。
绑定后通过 `cap::sequence_view` 的 `size()` 和 `at(i)` 访问元素。每次使用元素位置时都会按下标重新定位。
显式绑定 `cap::access::read_write` 可通过位置写值，或按适配器支持调用 `insert`、`erase`、`move`。带身份的插入通过 `cap::sequence_identity` 同时提交 GUID 和值。

映射和集合 默认绑定只读视图。两者均提供 `size()`、`contains(key)` 和同步 `visit`。回调返回 false 时停止，借用只在回调内有效。键的类型和注册代须与宿主匹配。

- `cap::associative_view` 的 `find(key)` 拥有键副本，每次使用时按容器的原生等价关系重新定位映射值。可写视图支持 `insert(key, std::move(candidate))` 和 `erase(key)`。
- `cap::set_view` 的可写视图通过 `insert(key)` 复制键，通过 `erase(key)` 删除。两个视图遇到重复插入或键不存在的删除均返回 false。
- 标准有序和无序容器均支持 `begin()/end()` 和范围 for。映射视图解引用为一对 `const_any_ref`，Set 解引用为一个 `const_any_ref`。迭代器副本独立前进，宿主须保持存活，结构修改后重新获取。无序容器的遍历顺序由宿主决定。
- 自定义适配器提供 `begin/end` 和只读前向迭代器时，映射视图通过 `key(it)/mapped(it)` 返回元素地址，Set 通过 `value(it)` 返回元素地址。只有同步访问的绑定可用 `visit`，其 `iterable()` 返回 false，`begin() == end()`。

二元组和 tuple 的类型信息由 `cap::tuple_facade::element_type(i)` 提供。绑定视图的 `at(i)` 按位置借用元素，可写元素通过返回引用的 `try_set(...)` 写入。可写视图通过 `as_const().at(i)` 读取只读元素。

通过 `type.capability<cap::variant>()` 获取 facade，用 `alternative_count()` 和
`alternative_type(i)` 查询候选。绑定实例后，`index()` 返回当前下标，`value()` 返回该分支的位置。
可写视图用 `emplace(i, std::move(candidate))` 安装同一注册代、类型匹配的候选。
位置和借用在切换分支后的有效性见[分支值](meta.md#分支值)。

内部容器类型能力保存 value/key、元素或候选类型的 `meta::type` 查询函数和容器操作函数。
`get_*_type()` 会优先返回已注册 meta 类型，未注册时返回未注册 C++ 类型视图；名称查询也会回退到默认显示名。

容器、指针、optional、pair、tuple 和 variant 这类类型不要求自身注册到 `meta::registry`。
业务对象、枚举、标量命名类型等需要被名称、GUID、反射属性或多态构造策略稳定识别的类型仍应显式注册。

容器、pair、tuple 和 variant 视图不要求值一定来自反射属性。反射属性场景可以先通过 `get_ref()` 创建 `any_ref`，
再调用对应的 `capability<C>()`；普通 `any` / `any_ref` 也可以直接创建视图：

通过映射视图插入并遍历键值：

```cpp
#include <caors/meta/cap/associative.h>

namespace cap = caors::meta::cap;
caors::unordered_map<int, int> values;
auto host = caors::meta::make_any_ref(values);
if (auto map = host.capability<cap::associative, cap::access::read_write>()) {
  int key = 1;
  if (map->insert(caors::meta::make_any_ref(key), caors::meta::make_any<int>(2))) {
    for (auto [k, v] : *map) {
      // k 和 v 都只读。通过 map->find(k) 可以取得映射值的可写位置。
    }
  }
}
```

### 注册表的所有权

宿主持有 `meta::registry_ref`，在发布后查询属性或方法。返回的类型、属性、方法视图借用该注册表。

```cpp
caors::meta::registry_builder builder;
auto status = builder.type<actor>("game.actor")
    .property<&actor::id>("id")
    .commit();
if (status.failed())
  return;
auto registry = builder.build().value();
auto reflected = registry.resolve<actor>();
```

宿主应检查提交和构建结果，见[注册失败处理](../guides/type-registration.md#注册失败处理)。

注册失败返回 `caors::error`，可直接与 Meta 注册错误枚举比较。

- `meta::registration_errc::invalid_type`：类型描述无效。
- `meta::registration_errc::invalid_argument`：传入无效实参，例如模块属性或函数的空指针。
- `meta::registration_errc::invalid_field`：类型或模块成员描述无效，例如属性名、方法名为空，或方法形参选项不匹配。
- `meta::registration_errc::duplicate_id`：同一个运行期类型 id 已注册。
- `meta::registration_errc::duplicate_name`：同一个名称已注册。
- `meta::registration_errc::duplicate_guid`：同一个非 nil 稳定 GUID 已注册。
- `meta::registration_errc::duplicate_field`：同一个类型或模块内存在重复属性名。
- `meta::registration_errc::duplicate_method`：同一个类型或模块内存在同名且签名相同的方法。不同签名可组成重载集。
- `meta::registration_errc::inconsistent_type`：目标类型已存在，但 meta 类型信息不一致。
- `meta::registration_errc::missing_base`：基类未注册。

重复注册同一个类型时，如果 meta 类型信息一致通常返回 `duplicate_id` 或成功保留已有数据；
如果属性名或同名方法的签名重复，会返回 `duplicate_field` / `duplicate_method`；如果同名、同 GUID
或同运行期类型 id 对应的 meta 类型信息不一致，会返回 `inconsistent_type` 或对应的重复错误。

## 当前已实现能力

- `any`：运行期 C++ 类型值拷贝。
- `any_ref`：运行期 C++ 类型非拥有引用。
- `cap::sequence_view` / `cap::set_view` / `cap::associative_view` / `cap::tuple_view` / `cap::variant_view`：容器、二元组、tuple-like 和 variant-like 类型的运行期视图。
- 属性声明类型的布局、值操作、类型语义和固定运行期能力集合通过 `meta::type` 提供。
- `meta::type` / `meta::property` / `meta::method`：全局属性和方法数据的推荐查询入口。
- `builder.type<T>("name")`：推荐的跨模块链式注册入口，属性和方法通过构建器直接登记。
- `meta::registry`：通过 `registry_ref` 借用的只读注册表。
- `registry.find_type(id)` / `registry.contains(id)`：类型查询入口。

## 相关入口

- 推荐公共头文件位于 `include/caors/meta/`：
  - `property.h`：属性元信息和属性访问。
  - `method.h`：成员方法元信息和运行期调用。
  - `meta/registry_builder.h`：`builder.type<T>("name")` 的属性和方法注册接口。
- `include/caors/meta.h` 是推荐 umbrella 头，包含属性和方法注册、查询入口。
- 类型名称和稳定 GUID 的静态声明见[类型定制点](traits.md#类型名称与稳定-guid)。
- `include/caors/meta/cap/intrinsic_traits.h` 提供 `std::vector`、`std::deque`、`std::list`、`std::forward_list`、`std::array`、`std::span`、
  `std::pair`、`std::tuple`、`std::variant`、`std::set`、`std::unordered_set`、`std::map`、`std::unordered_map` 以及 CAORS 容器别名的默认 traits 特化。
- `include/caors/meta/cap/intrinsic_traits.h` 是 STL/CAORS 容器和反射 traits 适配的聚合入口，不包含序列化 codec。
- `include/caors/meta/value.h` 是 meta value umbrella 头，提供运行期值和借用入口；持久化数据使用 `caors::value`。
- 相关可运行示例位于 `examples/meta/` 和 `examples/serialization/`，示例组织规则见
  [examples/README.md](../../examples/README.md)。
- 行为测试按 meta 能力主题位于 `tests/meta/property/`、`tests/meta/method/`、`tests/meta/value/`
  等目录，测试组织规则见 [tests/README.md](../../tests/README.md)。
