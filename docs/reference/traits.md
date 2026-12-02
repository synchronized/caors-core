<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Traits

类型名称和对象指针的扩展点位于 `caors::traits`。反射能力的强类型适配位于 `caors::meta::cap`。

## 头文件边界

- `caors/traits/type_name.h` 和 `caors/traits/object_ptr.h` 提供类型名称和对象指针的主模板。
- `caors/meta/cap/sequence.h` 提供顺序容器的 Facade 和 View。
- 各能力子目录的 `traits.h` 定义适配主模板，`std.h` 提供相应的标准库特化。例如顺序容器使用 `caors/meta/cap/sequence/traits.h` 和 `caors/meta/cap/sequence/std.h`。
- `caors/meta/cap/intrinsic_traits.h` 汇集描述符装配使用的内置适配。

## type_name<T>

`traits::type_name<T>` 是 C++ 类型到默认类型名的映射。用户类型可以特化它，也可以在注册时直接传入名称。

```cpp
namespace caors::traits {

template <>
struct type_name<game::actor> {
  inline static constexpr std::string_view value = "game.actor";
};

} // namespace caors::traits
```

没有默认类型名的类型仍然可以通过显式注册使用：

```cpp
caors::registration::type_<game::actor>("game.actor");
```

## wrapper_traits<T>

`meta::cap::wrapper_traits<T>` 描述某个类型是否是 wrapper，以及它的序列化语义。

```cpp
namespace caors::meta::cap {

template <typename T>
struct wrapper_traits<game::box<T>> {
  static constexpr bool is_wrapper = true;
  static constexpr bool nullable = false;
  static constexpr wrapper_semantics semantics = wrapper_semantics::inline_value;
  using wrapped_type = T;
};

} // namespace caors::meta::cap
```

`wrapper_semantics` 当前含义：

- `none`：不是 wrapper，也不是需要特殊处理的指针。
- `inline_value`：序列化时按内部 `T` 本体处理。
- `unsupported`：能识别形态，但当前不支持展开或序列化。

## wrapper_access<T>

`meta::cap::wrapper_access<T>` 是可选访问适配。只要系统需要读取、修改、重置或按需构造 wrapper
内部值，就应同时特化它。

```cpp
namespace caors::meta::cap {

template <typename T>
struct wrapper_access<game::box<T>> {
  using wrapped_type = T;

  static const wrapped_type* value(const game::box<T>& source) noexcept;
  static wrapped_type* mutable_value(game::box<T>& source) noexcept;
  static bool has_value(const game::box<T>& source) noexcept;
  static bool reset(game::box<T>& source) noexcept;
  static bool ensure_value(game::box<T>& source);
  static bool ensure_value(game::box<T>& source, caors::memory_resource* resource);
};

} // namespace caors::meta::cap
```

第二个 `ensure_value` 重载是可选的。反序列化上下文提供 `memory_resource` 时，序列化层会优先调用
这个重载；没有提供时或 wrapper 不支持资源接管时，可以只实现普通 `ensure_value(source)`。

标准 wrapper 的资源语义：

- 普通 `std::unique_ptr<T>` 的 deleter 类型固定，空值构造和非多态读回保持标准 `new` / `delete`
  语义，不接管 `memory_resource`。
- `caors::memory::unique_ptr<T>` 使用可擦除 deleter。反序列化上下文提供 `memory_resource` 时，可以保存匹配的销毁回调。
- `std::shared_ptr<T>` 在上下文提供 `memory_resource` 且需要构造空内部值时，使用
  `std::allocate_shared<T>(caors::allocator<T>{resource})`。用户已经创建好的 `shared_ptr` 保持其原始控制块和分配策略。
- `std::optional<T>` 在自身对象内部原地构造 `T`，不单独分配；反序列化上下文提供 `memory_resource`
  时，会优先通过标准 uses-allocator 规则构造 allocator-aware 的 `T`。

对象引用不再作为 `wrapper_semantics` 的一种。需要按对象 id 序列化的引用类型应适配
`traits::object_ptr_traits<T>` 和 `traits::object_ptr_access<T>`，然后通过
`any_ref::get_capability<objects::ptr_capability>()` 查询对象指针视图。`objects::make_ptr_view(any_ref)`
是高级适配层使用的显式 view 工厂，普通 traits 使用说明不把它作为首选入口。

## object_ptr_traits<T>

`traits::object_ptr_traits<T>` 描述某个类型是否表达对象指针语义。对象指针不拥有对象，也不按内部
对象值展开；反射和序列化会把它作为对象身份引用处理。

```cpp
namespace caors::traits {

template <>
struct object_ptr_traits<game::actor_ptr> {
  static constexpr bool is_object_ptr = true;
  using object_type = game::actor;
};

} // namespace caors::traits
```

## object_ptr_access<T>

`traits::object_ptr_access<T>` 提供对象指针的读取和写回适配。`set()` 收到 `nullptr` 时应清空引用；
收到非空对象时应检查实际类型是否兼容。

```cpp
namespace caors::traits {

template <>
struct object_ptr_access<game::actor_ptr> {
  static caors::object* get(const game::actor_ptr& source) noexcept;
  static bool set(game::actor_ptr& source, caors::object* instance) noexcept;
};

} // namespace caors::traits
```

## 容器 traits

容器 traits 用于让 meta、serialization 和 object 等上层模块以统一方式识别容器形态。

- `meta::cap::sequence_traits<T>`：顺序容器，例如 vector、array、span。
- `meta::cap::set_traits<T>`：集合容器，例如 unordered_set、set。
- `meta::cap::associative_traits<T>`：关联容器，例如 unordered_map、map。
- `meta::cap::pair_traits<T>`：二元组，例如 pair。
- `meta::cap::tuple_traits<T>`：tuple-like 类型。
- `meta::cap::variant_traits<T>`：variant-like 类型。

容器主模板及其特化位于 `caors::meta::cap`，标准库适配按能力组织。

顺序容器如果支持读入时调整大小，应提供 `resize(values, size)`。如果新增元素需要接收
`serialization::context::resolvers.memory.result_resource`，可以额外提供资源感知重载：

```cpp
static bool resize(my_sequence& values, std::size_t size);
static bool resize(my_sequence& values, std::size_t size, caors::memory_resource* resource);
```

第二个重载是可选的。反序列化层在上下文提供 `resolvers.memory.result_resource` 时会优先调用它；标准
`std::vector`、`std::deque`、`std::list` 和 `std::forward_list` 适配会用该资源构造新增的
allocator-aware 元素。该资源不会替换已经存在的容器 allocator，也不会改变已有元素的分配来源。

集合和关联容器的只读遍历统一通过 iterator 暴露。标准容器会自动使用成员 `begin()` / `end()`；
自定义 traits 如果包装了内部容器或没有公开成员迭代器，应在 traits 中显式声明 iterator 入口。
`for_each` 不再作为 set / associative 运行期 ops 的主遍历协议。

集合 traits 示例：

```cpp
template <>
struct caors::meta::cap::set_traits<my_set> {
  static constexpr bool is_set = true;
  using element_type = int;
  using const_iterator = my_set::const_iterator;

  static std::size_t size(const my_set& values) noexcept;
  static const_iterator begin(const my_set& values) noexcept;
  static const_iterator end(const my_set& values) noexcept;
  static const element_type* value(const const_iterator& iterator) noexcept;
  static void clear(my_set& values);
  static bool insert(my_set& values, element_type value);
};
```

如果 `*iterator` 本身就是 `const element_type&`，`value(iterator)` 可以省略。

关联容器 traits 示例：

```cpp
template <>
struct caors::meta::cap::associative_traits<my_map> {
  static constexpr bool is_associative = true;
  using key_type = int;
  using mapped_type = caors::string;
  using const_iterator = my_map::const_iterator;

  static std::size_t size(const my_map& values) noexcept;
  static const_iterator begin(const my_map& values) noexcept;
  static const_iterator end(const my_map& values) noexcept;
  static const key_type* key(const const_iterator& iterator) noexcept;
  static const mapped_type* mapped(const const_iterator& iterator) noexcept;
  static void clear(my_map& values);
  static bool insert(my_map& values, key_type key, mapped_type value);
};
```

如果 iterator 解引用后提供 `first` / `second`，`key(iterator)` 和 `mapped(iterator)` 可以省略。

## 模块依赖方向

推荐依赖方向：

```text
core
  ↑
traits
  ↑
adapters / meta / serialization / object
```

`traits` 不应依赖 `meta` 或 `serialization`。当扩展点需要共享基础枚举或值类型时，
优先放在 `traits` 或 `core`，再由上层模块引用。
