<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Core

本文档说明 CAORS core 主题。该主题放置不依赖对象、反射、序列化等上层模块的通用基础类型和基础容器。

## 当前范围

当前已实现：

- `caors/base/string_name.h`：运行期字符串名。旧包含路径 `caors/core/string_name.h` 转发到同一类型。
- `caors/base/guid.h` 提供 128 位稳定标识值类型。
- `caors/base/type_guid.h` 提供基于 `guid` 的稳定类型标识。
- `caors/base/sha256.h` 提供一次性和分块的内容摘要。
- `caors/base/clock.h` 提供标准单调时钟和系统时钟的别名。
- `caors/core/containers.h`：基于 CAORS allocator 的基础容器和容器别名。

后续可以按需要扩展：

- 容器与运行期查找使用的快速哈希。
- 与 CAORS 内存系统适配的更多基础容器，例如 `stable_vector`。

## 内容摘要

使用 `caors::base::sha256(bytes)` 计算连续字节的摘要。输入按原始字节处理，空输入也有确定的摘要。返回的 `sha256_digest` 含标准顺序的 32 字节。要计算多段数据，可让同一个 `sha256_hasher` 依次接收各段。

```cpp
caors::base::sha256_hasher hash;
for (std::span<const std::byte> chunk : chunks) {
  if (auto status = hash.update(chunk)) {
    return caors::unexpected{status};
  }
}
return hash.digest();
```

`digest()` 读取当前摘要，随后可继续追加。复制对象可以从共同前缀分叉计算。调用结束后即可释放输入，哈希器只保存固定大小的状态。同一对象的写入需要外部同步。累计超过 `2^61 - 1` 字节时，追加操作返回 `errc::invalid_argument` 并保留原状态。持久化结构化数据的摘要时，调用方需固定编码和版本。[SHA-256 规范](https://doi.org/10.6028/NIST.FIPS.180-4)

## 时钟

计算耗时、超时或截止时间使用 `caors::base::steady_clock`。记录日历时间使用 `caors::base::system_clock`，读数可随系统校时变化。两者直接使用对应的 C++20 `std::chrono` 类型，可与已有 duration、time_point 和标准库 API 配合。序列化系统时间点时按 Unix epoch 毫秒保存。[时间序列化](serialization.md)

## string_name

通过 `<caors/base/string_name.h>` 使用 `caors::base::string_name`。Meta 注册类型或字段时可显式驻留名称；按外部文本查询时使用 `find`，首次查询也无需分配。

```cpp
using caors::base::string_name;
const auto actor = string_name::intern("game.actor");
const auto existing = string_name::find("game.actor");
if (existing && *existing == actor) {
  std::string_view bytes = actor.view();
}
```

空文本对应空名称，`find("")` 返回含空名称的 optional。未登记的非空文本返回 `std::nullopt`。文本可以包含零字节。相同字节在同一共享 Runtime 内对应同一条目；名称和 `view()` 借用的字符在 Runtime 存活期间有效。宿主与动态库需要链接同一份 Runtime。持久化时保存文本。

`string_name::hash` 对名称读取缓存的内容哈希，对 `std::string_view` 直接计算相同哈希。配合 `std::equal_to<>` 可在哈希容器中按文本查找；`std::hash<string_name>` 继续支持以名称为键。排序按字节字典序，配合 `std::less<>` 的有序容器也能用文本查询。

`name.string()` 返回拥有文本的 `caors::base::string`。传入 `std::pmr::memory_resource&` 可指定返回字符串的资源，该资源须活过字符串。`caors::core::string` 与返回类型相同，Meta 类型名为 `caors.string`。`to_string()` 返回 `std::string`。Meta 和旧 Core 入口使用同一 Base 类型与同一驻留池。

## guid

`caors/base/guid.h` 提供 `caors::base::guid`。它按标准文本顺序保存 16 字节，默认值为全零，比较按字节字典序进行。

```cpp
constexpr auto dns = caors::guid::literal("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
auto id = caors::guid::v5(dns, "www.example.com");
std::array<char, caors::guid::text_size> buffer;
auto text = id.format_to(buffer); // 视图的有效期取决于 buffer
```

`literal()` 在编译期检查文本。`parse()` 接受同样的 8-4-4-4-12 格式，允许大小写十六进制，失败时返回 `std::nullopt`。`from_bytes()` 按调用方给定的字节顺序构造。`format_to()` 输出 36 个小写标准格式字符，末尾不写零。需要拥有文本时使用 `string()`。

`v4()` 从平台随机源取熵，失败时返回 `std::nullopt`。`v5()` 将命名空间的 16 字节与名称的原始字节顺次输入 SHA-1，相同输入得到同一标识。名称可含零字节，文本编码与规范化由调用方决定。[RFC 9562 示例](https://www.rfc-editor.org/rfc/rfc9562.html#appendix-A)

旧 Core 头文件、`caors::core::guid` 和根命名空间别名仍可使用。宿主和传递 GUID 的动态库升级时须一起重编译。已有持久化文本和字节数组可直接读取。

## type_guid

`type_guid` 是专门用于类型身份的稳定 GUID 包装。它定义在 `caors/base/type_guid.h`，旧 Core 头文件可继续使用，根命名空间下保留
`caors::type_guid` 作为常用值类型别名：

```cpp
auto parsed = caors::guid::parse("5ed39a97-7b20-4d87-86ac-e62a4a615b10");
caors::type_guid id{*parsed};
```

需要注意：

- `type_guid` 不等于 `meta::type_id`；前者用于跨进程、跨版本稳定识别，后者只用于当前进程内注册表索引。
- `type_guid` 不应由 `string_name` 或运行期 hash 自动派生。
- 没有长期序列化或资源引用需求的临时类型可以保持 nil。

相关测试位于 `tests/core/`，测试组织规则见 [tests/README.md](../../tests/README.md)。

## 对象所有权与擦除存储

`core::make_owned<T>(args...)` 在 Base 固定堆上直接构造对象，`core::make_owned_as<Base, Derived>(args...)` 返回基类视图。移动 `owned_object` 保留完整对象的地址，销毁句柄时调用具体类型的析构函数。借用在销毁或重置时失效。[对象所有权公共头](../../include/caors/core/owned_object.h)

`core::erased_storage` 持有单个对象，调用方保存类型信息。`emplace<T>(args...)` 成功后替换原值，失败时保留原值。可无异常移动的小对象使用内联存储，其地址在句柄移动时改变；其余对象在借用的资源上构造，移动句柄可保留对象地址。资源与提供析构代码的模块须活过对象。[擦除存储公共头](../../include/caors/core/erased_storage.h)

## 字节缓冲和不可变值

`core::byte_buffer` 独占可增长的写入缓冲，`resize_uninitialized` 扩展出的字节须先写完。使用 Base 长期堆时，`std::move(bytes).freeze()` 将完整分配交给 `shared_byte_buffer`，切片继续持有同一分配。冻结后所有旧可写视图失效。来自外部资源的内容可通过 `shared_byte_buffer::copy(bytes.view())` 复制发布。[字节缓冲公共头](../../include/caors/core/byte_buffer.h)

`core::value` 保存 null、布尔、有符号和无符号整数、两种浮点宽度、GUID、字符串、二进制、记录、序列、映射和带标记的值。记录按拥有的名称排序；映射采用严格类型键；身份序列要求每项具有唯一非 nil GUID。构造函数复制借用文本和输入集合，子值可以独立持有。结构相等与进程内哈希区分数值种类，同种浮点的 NaN 相等。[值类型公共头](../../include/caors/core/value/value.h)

需要逐项编辑时使用 `record_builder`、`sequence_builder` 或 `map_builder`。记录构建器拥有字段名称，
插入重复项或修改缺失项时返回错误。序列构建器按位置编辑并校验元素身份。映射严格区分有符号和无符号键。
`std::move(builder).build()` 在校验后发布独立值并清空构建器；发布后的值可活过暂存资源。[构建器公共头](../../include/caors/core/value/builder.h)

`numeric_cast<T>(value)` 可显式转换四种数值。只有目标类型能精确表示输入时才成功；
调用方可区分错误种类、越界、精度损失、带小数部分和非有限值转整数。整数转浮点按有效位判断，
例如 16,777,217 转成 `float` 会返回精度错误，16,777,218 可以精确表示。[数值转换公共头](../../include/caors/core/value/numeric.h)

`core::read_path` 返回拥有的子值，`core::replace_path` 返回新根。字段、序列位置、元素身份、映射键与分支标记均严格匹配；失败结果记录具体步序和原因。空路径指向整棵树。[路径公共头](../../include/caors/core/value/path.h)

`core::diff(before, after)` 生成确定性的补丁，`apply_patch(before, patch)` 返回修改后的新根。
需要撤销时使用 `apply_patch_with_inverse`，将返回的 `inverse` 应用于同次返回的 `output`。
批中任一步失败，错误包含从零开始的操作序号和路径步序，原树保持有效。

八种操作覆盖整值替换、记录字段和映射键的插入与移除，以及序列元素的插入、移除和移动。
容器操作的路径指向容器；替换的路径指向被替换值。源元素在位置序列中按下标、在身份序列中按 GUID 定位。
每步均使用先前步骤生效后的顺序。插入允许使用末尾下标，移动的目的下标表示元素在移动完成后的位置。
例如，长度为 3 的序列从 0 移到 2，会把首项放在末尾。[补丁公共头](../../include/caors/core/value/patch.h)

## 可调用对象

`core::unique_function<R(Args...)>` 独占调用目标。它支持只移动的捕获、可变函数对象，以及用 `std::in_place_type<T>` 直接构造的不可移动目标。调用会转发实参、返回值和目标异常。对空句柄调用会触发 `CAORS_FATAL`。后备资源和保存目标代码的模块都须活过目标。[可调用对象公共头](../../include/caors/core/unique_function.h)

同步订阅支持拥有回调和显式借用。嵌套广播、连接失效和迁移示例见[信号参考](events.md#signal)。

## 基础容器

`caors/core/containers.h` 提供使用 CAORS allocator 的轻量别名，以及带内联存储的
`small_vector`：

```cpp
caors::vector<int> values;
caors::list<int> queue;
caors::string text;
caors::hash_map<int, caors::string> names;
caors::small_vector<int, 8> recent_values;
```

Core 与根命名空间的容器名指向对应的 Base 容器。默认分配器使用固定 CAORS 资源，跨资源赋值和显式复制的行为见[内存参考](memory.md#base-容器)。

需要显式资源时，可以直接传入 `caors::allocator<T>`，或使用工厂函数传入 `memory_resource`：

```cpp
caors::tracking_resource tracking(&caors::get_system_memory_resource());
caors::vector<int> values{caors::allocator<int>{&tracking}};

auto default_values = caors::make_vector<int>();
auto queue = caors::make_list<int>(&tracking);
auto text = caors::make_string(&tracking);
auto map = caors::make_hash_map<int, caors::string>(&tracking);
std::pmr::monotonic_buffer_resource scratch;
auto recent_values = caors::make_small_vector<int, 8>(scratch);
```

三个名称 `caors::small_vector`、`base::small_vector` 和 `base::small_vector` 指向同一类型。
直接包含 `caors/base/small_vector.h` 即可使用 Base 入口。默认构造时可在对象内追加前 `N` 个元素，
溢出时通过绑定的标准 PMR 分配连续缓冲区。扩容、插入、收缩和交换都可能使引用和迭代器失效。
宿主与动态库须使用匹配的 C++ ABI，资源须活过借用它的容器和元素。复制、移动与交换规则见[Base 容器](memory.md#base-容器)。

Meta 将它识别为顺序容器，类型身份包含元素类型和内联容量，例如
`caors.small_vector<int,8>`。JSON 和 MessagePack 只保存元素序列，不保存容量或当前存储模式。
是否在具体组件中替换普通 vector，仍需依据真实元素数量分布和基准结果决定。
