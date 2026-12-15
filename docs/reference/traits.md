<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Traits

类型名称和稳定 GUID 的定制点位于 `caors`。反射能力的强类型适配位于 `caors::meta::cap`。

## 头文件边界

- 只为业务类型特化 `caors::type_declaration_traits<T>` 时，可使用轻量头 `caors/identity/type_declaration_traits.h`。它不引入标准库时间和路径的声明表。查询前须包含完整入口，避免在内置特化可见前实例化主模板。
- 游戏公共头可只包含 `caors/identity/type_declaration.h`，为自己的类型声明并读取名称与 GUID。该入口包含标准库的 `<chrono>` 和 `<filesystem>`，通过 `containers/string_fwd.h` 引入字符串别名。只查询声明无需分配器实现或链接 Runtime。构造 `caors::string` 和 `caors::string_name` 时分别包含 `caors/containers/string.h` 和 `caors/identity/string_name.h`。
- `caors/identity/stable_type_id.h` 提供持久身份值类型、解析和散列。数学类型使用 [数学声明头](math.md#只读取数学类型的名称与-guid)。
- `caors/meta/cap/sequence.h` 提供顺序容器的 Facade 和 View。
- 各能力子目录的 `traits.h` 定义适配主模板，`std.h` 提供相应的标准库特化。例如顺序容器使用 `caors/meta/cap/sequence/traits.h` 和 `caors/meta/cap/sequence/std.h`。
- `caors/meta/cap/intrinsic_traits.h` 汇集描述符装配使用的内置适配。

## 类型名称与稳定 GUID

每个类型只特化一次 `caors::type_declaration_traits<T>`。将特化放入公共头，确保所有翻译单元在首次查询任一字段或实例化原生描述前看到相同的声明。名称文本须具有静态存储期。

```cpp
#include "caors/identity/type_declaration.h"

template <> struct caors::type_declaration_traits<game::actor> {
  static constexpr caors::type_declaration value{
      .stable_id = caors::stable_type_id::literal("e4902927-4f7a-469d-a177-5fe63ae767dc"),
      .name = "game.actor"};
};
```

`caors::declared_type<T>()` 按值返回完整声明。只需一个字段时使用 `caors::declared_type_name<T>()` 或 `caors::declared_stable_type_id<T>()`。三种查询都忽略顶层 cv/ref，保留指针层级。可省略任一字段，名称默认为空视图，持久身份默认为 nil。未特化的类型也使用这两个默认值。Meta 可组合出 `std.vector<i32>` 等名称，Identity 仅读取声明。

迁移时将 `type_name_traits<T>` 的文本和 `stable_type_id_traits<T>` 或 `type_guid_traits<T>` 的身份合并到同一特化，保持原名称和 GUID 字面量。原 `declared_type_guid<T>()` 调用改用 `caors::declared_stable_type_id<T>().value()` 取得原始 GUID。
`stable_type_id::parse` 在格式错误时返回空 optional，合法的全零文本返回有值的 nil。

注册时可以补充缺少的名称或 GUID。注册代对组合名称的处理见[反射类型模型](meta.md)。序列化使用所属注册代的最终 GUID；需要跨版本保存身份时应保持该 GUID 稳定。

## 规范标量名称与持久身份

`caors/identity/type_declaration.h` 提供下表中的静态声明。查询声明无需注册。通过 Meta 注册这些类型时可省略名称和 GUID，显式指定的值须与声明一致。

| C++ 类型 | 默认名称 | 固定 GUID |
| --- | --- | --- |
| `bool` | `bool` | `15792a12-3790-4f06-8a13-eeba9368bd7f` |
| `std::int8_t` | `i8` | `2d64f3d4-eb81-4e16-878b-e9865ef2a884` |
| `std::uint8_t` | `u8` | `8a38543f-d295-43b3-a7bc-a8ac12c95f0b` |
| `std::int16_t` | `i16` | `169a1782-7ac0-483a-88de-584995f2cab3` |
| `std::uint16_t` | `u16` | `057d9136-4790-4e50-be54-bcca60bd8415` |
| `std::int32_t` | `i32` | `705f4179-7f85-481c-96f4-af6cdc5bc9db` |
| `std::uint32_t` | `u32` | `8b38e160-f171-4b93-88a5-1e40ad1af0db` |
| `std::int64_t` | `i64` | `6f47282e-802d-42cf-b6c2-e77946c26cf0` |
| `std::uint64_t` | `u64` | `8a25cbd8-466b-4840-81fa-99dbbde33e6b` |
| `float` | `f32` | `a15a5fa2-80d9-4686-a171-b991a736c80a` |
| `double` | `f64` | `cfccc004-4262-41e0-8342-0d23238a0d7e` |

整数按 C++ 类型匹配。若 `std::int32_t` 是 `int` 的别名，两者共享 `i32` 和同一个 GUID，`std::vector<int>` 的默认组合名为 `std.vector<i32>`。跨平台数据应显式使用定宽类型。

在 MSVC x64 上，`long` 与 `int` 同为 32 位，但 `long` 保留名称 `long`，默认 GUID 为 nil。在 `std::int64_t` 是 `long` 别名的平台上，`long` 使用 `i64`，独立的 `long long` 保留 `long_long`。`char` 和 `long double` 也没有默认持久身份。运行时 `type_id_of<T>()` 的规则不变。

## 常用库类型的名称与持久身份

下表与标量使用相同的声明入口和注册规则。原先包含 `caors/identity/type_name.h` 的代码改为包含 `caors/identity/type_declaration.h`。项目若已为下表类型分配其他 GUID，升级时需同步迁移注册代码和持久化数据。

| C++ 类型 | 默认名称 | 固定 GUID |
| --- | --- | --- |
| `std::string` | `std.string` | `3a700a36-50fc-46c6-882a-e770250defd6` |
| `caors::string` | `caors.string` | `e53cec32-8025-4dc2-bb1f-8aa09826ad5a` |
| `std::string_view` | `std.string_view` | `32eb257a-83b3-4638-b352-74be780beea6` |
| `std::filesystem::path` | `std.filesystem.path` | `a0d04c14-666e-4070-bc92-953cac4ba9c6` |
| `std::chrono::nanoseconds` | `std.chrono.nanoseconds` | `7fa23043-e9be-426c-b4db-7e084f3c0365` |
| `std::chrono::microseconds` | `std.chrono.microseconds` | `892576b4-2387-4454-b594-b1a153deb8ee` |
| `std::chrono::milliseconds` | `std.chrono.milliseconds` | `fc270697-1d71-41e8-b6ad-f0a20ec07834` |
| `std::chrono::seconds` | `std.chrono.seconds` | `71400b94-a3a7-490f-87b8-a276686b107a` |
| `std::chrono::minutes` | `std.chrono.minutes` | `ebb3c3cd-da34-4a3c-81c5-0f0122c0cc45` |
| `std::chrono::hours` | `std.chrono.hours` | `ea2857ff-a9d4-425a-845d-64d3df9d45c7` |
| `std::chrono::system_clock::time_point` | `std.chrono.system_clock.time_point` | `afd6dd8b-4782-4f74-9ba0-61c589e5d7f0` |
| `caors::guid` | `caors.guid` | `09c2f449-8fdb-4385-9e86-802df809c683` |
| `caors::stable_type_id` | `caors.stable_type_id` | `7f3176b6-8f96-441c-84da-2164dcf75125` |
| `caors::string_name` | `caors.string_name` | `cbe9d06f-7922-4890-ae7d-a2a535376565` |

`caors::string_view` 与 `std::string_view` 是同一类型。`caors::string` 和 `std::string` 使用不同分配器，持久身份各自独立。`caors::stable_type_id` 这一行标识包装类型本身，实例存储的值仍可指向其他类型。

固定 GUID 不会自动绑定序列化 Codec，也不规定时间精度、路径编码或借用视图的生命周期。

## 对象引用适配

持久引用使用 `meta::cap::identity_reference_traits<T>`。显式声明引用领域、目标类型及 GUID 的读取操作，需要写回时再提供写入操作。对象表由宿主维护。[引用适配声明](../../include/caors/meta/cap/identity_reference/traits.h) · [宿主对象所有权](objects.md#宿主对象所有权)

## 容器 traits

容器 traits 用于让 反射和序列化以统一方式识别容器形态。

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

Identity 提供类型名称和 GUID 的定制点。各反射能力的 traits 归对应的 Meta 能力目录；Serialization 通过冻结计划使用反射提供的数据和操作。
