<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Traits

类型名称和稳定 GUID 的定制点位于 `caors::core`。反射能力的强类型适配位于 `caors::meta::cap`。

## 头文件边界

- `caors/core/type_name.h` 提供 `type_name_traits<T>` 和名称查询，`caors/core/type_guid.h` 提供 `type_guid_traits<T>` 和 GUID 查询。
- `caors/meta/cap/sequence.h` 提供顺序容器的 Facade 和 View。
- 各能力子目录的 `traits.h` 定义适配主模板，`std.h` 提供相应的标准库特化。例如顺序容器使用 `caors/meta/cap/sequence/traits.h` 和 `caors/meta/cap/sequence/std.h`。
- `caors/meta/cap/intrinsic_traits.h` 汇集描述符装配使用的内置适配。

## 类型名称与稳定 GUID

两个 trait 可以独立特化。把特化放在使用该类型的翻译单元都能看见的公共头中，位于首次查询或实例化原生描述之前。名称文本须具有静态存储期。

```cpp
#include "caors/core/type_name.h"
#include "caors/core/type_guid.h"

template <> struct caors::core::type_name_traits<game::actor> {
  static constexpr std::string_view value = "game.actor";
};

template <> struct caors::core::type_guid_traits<game::actor> {
  static constexpr auto value = caors::guid::literal("e4902927-4f7a-469d-a177-5fe63ae767dc");
};
```

通过 `core::declared_type_name<T>()` 和 `core::declared_type_guid<T>()` 读取声明。查询忽略顶层 cv/ref，未声明时分别返回空视图和 nil GUID。Meta 可以组合出 `std.vector<int>` 等容器名称，Core 查询仅返回 trait 的声明值。

注册时可以补充缺少的名称或 GUID。注册代对组合名称的处理见[反射类型模型](meta.md)。序列化使用所属注册代的最终 GUID；需要跨版本保存身份时应保持该 GUID 稳定。

## wrapper_traits<T>

`meta::cap::wrapper_traits<T>` 描述包装类型的形态、可空性和内部类型，供反射查询。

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

反射调用方可通过 `type.wrapper()` 或 `property.wrapper_semantics()` 读取形态。`none` 表示普通类型，`inline_value` 表示描述了内部值（如 `T*` 或 `std::optional<T>`），`unsupported` 表示已识别但未提供内部访问（如 `std::weak_ptr<T>`）。

序列化 Plan 对 `std::optional<T>` 使用 `meta::cap::optional`。选中的裸指针、智能指针或借用字段需要显式持久化策略，例如为业务类型登记 Codec、为身份引用登记 `meta::cap::identity_reference`，或通过属性 getter/setter 暴露需要保存的值。[序列化参考](serialization.md)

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

冻结 Plan 恢复序列时先构造元素候选，再通过序列能力写回。可变长序列支持插入和擦除，固定长度序列要求输入元素数匹配。自定义 Codec 或工厂需要指定结果资源时，从构造回调接收调用方的 `execution_options::result_resource`。[恢复实现](../../src/caors/serialization/plan/plan_restore.cpp)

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
