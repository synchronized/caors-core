<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Core

本文档说明 CAORS core 主题。该主题放置不依赖对象、反射、序列化等上层模块的通用基础类型和基础容器。

## 当前范围

当前已实现：

- `caors/base/string_name.h`：运行期字符串名。旧包含路径 `caors/core/string_name.h` 转发到同一类型。
- `caors/base/guid.h` 提供 128 位稳定标识值类型。
- `caors/base/type_guid.h` 提供基于 `guid` 的稳定类型标识。
- `caors/core/containers.h`：基于 CAORS allocator 的基础容器和容器别名。
- `caors/core/locator.h`：非拥有的进程级服务定位器。

后续可以按需要扩展：

- 基础 hash 工具。
- 与 CAORS 内存系统适配的更多基础容器，例如 `stable_vector`。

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

`name.string()` 返回拥有文本的 `caors::base::string`。传入 `std::pmr::memory_resource&` 可指定返回字符串的资源，该资源须活过字符串。原来用旧资源指针的代码可以从 `name.view()` 和旧分配器显式构造 `caors::core::string`。`to_string()` 返回 `std::string`。Meta 和旧 Core 入口使用同一 Base 类型与同一驻留池。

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

上述标准容器别名使用 `caors::allocator<T>`，不会修改进程级 `std::pmr` 默认资源，也不会影响宿主程序或其他库。
直接默认构造 `caors::vector<T>` / `caors::list<T>` / `caors::string` / `caors::hash_map<K, V>` 时会捕获当前
CAORS 默认 `memory_resource`。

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

三个名称 `caors::small_vector`、`core::small_vector` 和 `base::small_vector` 指向同一类型。
直接包含 `caors/base/small_vector.h` 即可使用 Base 入口。默认构造时可在对象内追加前 `N` 个元素，
溢出时通过绑定的标准 PMR 分配连续缓冲区。扩容、插入、收缩和交换都可能使引用和迭代器失效。
宿主与动态库须使用匹配的 C++ ABI，资源须活过借用它的容器和元素。复制、移动与交换规则见[Base 容器](memory.md#base-容器)。

Meta 将它识别为顺序容器，类型身份包含元素类型和内联容量，例如
`caors.small_vector<int,8>`。JSON 和 MessagePack 只保存元素序列，不保存容量或当前存储模式。
是否在具体组件中替换普通 vector，仍需依据真实元素数量分布和基准结果决定。

## 服务定位器

`locator<T>` 是一个轻量的进程内服务定位器，用于保存默认资源管理器、文件系统、配置服务等全局可选服务：

```cpp
struct file_system {};

file_system fs;
caors::locator<file_system>::set(&fs);

auto* current = caors::locator<file_system>::get();
```

它只保存非拥有指针，不负责创建或销毁服务对象。调用方必须保证服务对象在定位器保存期间保持存活。

测试或临时替换服务时可以使用 `with()` 自动恢复旧值：

```cpp
caors::locator<file_system>::with(&fs, [] {
  auto* current = caors::locator<file_system>::get();
});
```

需要注意：

- `get()` 未设置时返回 `nullptr`，不会自动构造服务。
- `set()` 和 `reset()` 会返回之前保存的指针，便于调用方恢复。
- `locator<T>` 不加锁；推荐只在初始化阶段、关闭阶段或测试隔离代码中修改。
- 多线程运行期切换服务时需要上层自行同步。
