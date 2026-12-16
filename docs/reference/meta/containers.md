<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 容器适配与元素访问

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

内置适配已覆盖 `std::tuple<Ts...>`。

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
位置和借用在切换分支后的有效性见[分支值](capability.md#分支值)。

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
