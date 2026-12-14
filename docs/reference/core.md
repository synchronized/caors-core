<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Core

本文档说明 CAORS core 主题。本页也列出 Core 使用的 Base、Identity 和 Containers 入口。

## 当前范围

当前已实现：

- `caors/identity/string_name.h`：运行期驻留名称。
- `caors/identity/guid.h` 提供 128 位稳定标识值类型。
- `caors/base/sha256.h` 提供一次性和分块的内容摘要。
- `caors/base/clock.h` 提供标准单调时钟和系统时钟的别名。
- `caors/containers/containers.h` 汇集 Containers 的基础容器。Core 的字节缓冲区和带身份的序列分别见 `caors/core/byte_buffer.h` 和 `caors/data/identified_sequence.h`。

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

通过 `<caors/identity/string_name.h>` 使用 `caors::string_name`。Meta 注册类型或字段时可显式驻留名称；按外部文本查询时使用 `find`，首次查询也无需分配。

```cpp
using caors::string_name;
const auto actor = string_name::intern("game.actor");
const auto existing = string_name::find("game.actor");
if (existing && *existing == actor) {
  std::string_view bytes = actor.view();
}
```

空文本对应空名称，`find("")` 返回含空名称的 optional。未登记的非空文本返回 `std::nullopt`。文本可以包含零字节。相同字节在同一共享 Runtime 内对应同一条目；名称和 `view()` 借用的字符在 Runtime 存活期间有效。宿主与动态库需要链接同一份 Runtime。持久化时保存文本。

宿主与插件共享同一份名称额度，默认 1,048,576 个非空名称、64 MiB 文本。条目按文本原始长度计费，重复名称和空名免费。`statistics()` 可读取用量，`set_limits()` 设置两项上限并返回 `caors::error`，低于现有用量时报告 `invalid_argument`。处理可能增长的输入时使用 `try_intern(text)`，返回 `result<string_name>`。额度用尽时 `error().code()` 为 `no_buffer_space`，启用异常时分配失败为 `not_enough_memory`。提高上限后可重试；已经取得的名称和视图继续有效。

连续注册多个名称时可使用 `string_name::try_intern(text, status)`，传入初始成功的 `caors::error`。首次失败会写入原始错误，随后使用同一状态的调用直接返回空名。空文本也返回空名，以 `status` 判断成功；需要单独重试时使用新的成功状态。

`string_name::hash` 对名称读取缓存的内容哈希，对 `std::string_view` 直接计算相同哈希。配合 `std::equal_to<>` 可在哈希容器中按文本查找；`std::hash<string_name>` 继续支持以名称为键。排序按字节字典序，配合 `std::less<>` 的有序容器也能用文本查询。

`name.string()` 返回拥有文本的 `caors::string`。传入 `std::pmr::memory_resource&` 可指定返回字符串的资源，该资源须活过字符串。其 Meta 类型名为 `caors.string`。`to_string()` 返回 `std::string`。Meta 与应用共享同一 Runtime 的 Identity 驻留池。

## guid

`caors/identity/guid.h` 提供 `caors::guid`。它按标准文本顺序保存 16 字节，默认值为全零，比较按字节字典序进行。

```cpp
constexpr auto dns = caors::guid::literal("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
auto id = caors::guid::v5(dns, "www.example.com");
std::array<char, caors::guid::text_size> buffer;
auto text = id.format_to(buffer); // 视图的有效期取决于 buffer
```

`literal()` 在编译期检查文本。`parse()` 接受同样的 8-4-4-4-12 格式，允许大小写十六进制，失败时返回 `std::nullopt`。`from_bytes()` 按调用方给定的字节顺序构造。`format_to()` 输出 36 个小写标准格式字符，末尾不写零。需要拥有文本时使用 `string()`。

`v4()` 返回 `result<guid>`，取熵失败时 `error().code()` 给出平台的原始错误码。`v5()` 将命名空间的 16 字节与名称的原始字节顺次输入 SHA-1，相同输入得到同一标识。名称可含零字节，文本编码与规范化由调用方决定。[RFC 9562 示例](https://www.rfc-editor.org/rfc/rfc9562.html#appendix-A)

类型注册、资源引用和存档使用同一个 `caors::guid` 值类型。声明稳定类型身份时应显式指定 GUID，例如 `caors::guid::literal("5ed39a97-7b20-4d87-86ac-e62a4a615b10")`。nil 表示未指定身份。改名时可以保留原 GUID，进程内查询继续使用 `type_id`。

相关测试位于 `tests/core/`，测试组织规则见 [tests/README.md](../../tests/README.md)。

## 对象所有权与擦除存储

`caors::make_owned<T>(args...)` 在 Memory 固定堆上直接构造对象，`caors::make_owned_as<Base, Derived>(args...)` 返回基类视图。句柄同时保存实际类型的 `type_id` 与完整对象地址，Meta 可据此通过基类视图存取派生对象。移动 `owned_object` 保留完整对象的地址，销毁句柄时调用具体类型的析构函数。借用在销毁或重置时失效。[对象所有权公共头](../../include/caors/core/owned_object.h)

`caors::erased_storage` 持有单个对象，调用方保存类型信息。`emplace<T>(args...)` 成功后替换原值，失败时保留原值。可无异常移动的小对象使用内联存储，其地址在句柄移动时改变；其余对象在借用的资源上构造，移动句柄可保留对象地址。资源与提供析构代码的模块须活过对象。[擦除存储公共头](../../include/caors/core/erased_storage.h)

## 字节缓冲和不可变值

`caors::byte_buffer` 独占可增长的写入缓冲，`resize_uninitialized` 扩展出的字节须先写完。使用 Memory 长期堆时，`std::move(bytes).freeze()` 在当前块从未借出可写地址时直接转交分配；若通过非常量的 `data()`、`view()`、下标或迭代器访问过当前块，则复制已写入的字节。只读访问可用 `std::as_const(bytes).view()`。切片继续共享冻结结果。冻结后所有旧可写视图失效。来自外部资源的内容可通过 `shared_byte_buffer::copy(bytes.view())` 复制发布。[字节缓冲公共头](../../include/caors/core/byte_buffer.h)

### 按容量限制字节缓冲

构造 `byte_buffer{budget}` 或 `byte_buffer{budget, resource}` 可让多个缓冲共享一份
[字节预算](memory.md#字节预算)。可变缓冲借用预算对象和资源，两者都要活过缓冲。
移动赋值会带走来源的预算与资源绑定。冻结后的不可变值只持有额度凭证，可以活过原预算对象。
普通构造和 `shared_byte_buffer::copy(bytes)` 不绑定预算。

```cpp
caors::memory_budget budget{96};
caors::byte_buffer bytes{budget};
bytes.resize(32);
if (bytes.try_reserve(64)) {
  // 扩容期间占 32 + 64 字节。成功后用量回落至 64，长度仍为 32。
  auto frozen = std::move(bytes).freeze();
}
```

- 按请求的容量计费，不含分配器页、对齐开销或共享控制块。`clear()` 和缩短长度保留容量及额度。
  所有者释放底层块后才归还额度。
- `try_reserve` 在容量超限、额度不足或分配可恢复地失败时返回 `false`。旧地址、容量、内容和额度保持不变。
  `reserve`、`resize`、`resize_uninitialized` 和 `append` 扩容遇到额度不足时抛出 `std::bad_alloc`，
  无异常构建会终止。需要处理拒绝时，先用 `try_reserve` 预留足够容量。
- 直接冻结转交整块容量。需要复制时，旧块仍占用额度，同时按有效长度申请副本额度。
  额度不足返回 `errc::out_of_memory`，仍可使用原缓冲。底层分配和控制块分配仍可能抛出异常。
  冻结空缓冲会释放预留容量。
- 非空切片和它的副本共同保留整块额度，最后一个所有者释放时归还。空切片不保留额度。

### 固定容量的受控写入

已知最大写入长度且能确定后端何时停止访问内存时，可使用
[`caors::byte_writer`](../../include/caors/core/byte_writer.h)。写入器只允许移动。
创建时在长期堆上清零整块存储，并准备共享控制块。可选预算仅在创建时借用，
非空结果及其切片持有整块容量对应的凭证。

```cpp
#include "caors/core/byte_writer.h"

caors::result<caors::shared_byte_buffer> make_header(caors::memory_budget& budget) {
  auto writer = caors::byte_writer::create(64, &budget);
  if (!writer)
    return caors::unexpected{writer.error()};
  auto output = writer->writable();
  output[0] = std::byte{0x43};
  output[1] = std::byte{0x41};
  return std::move(*writer).finish(2);
}
```

示例只发布前两个字节，最后一个非空所有者释放前占用 64 字节额度。控制块开销另计。
长度超过可表示范围时创建返回 `invalid_argument`，预算不足或可恢复的分配失败返回
`out_of_memory`。无异常构建仍受底层堆不可恢复的分配失败限制。

异步操作应自行持有写入器，等待者只持有完成句柄。移交到另一线程时由调用方同步。
后端停止访问写入区后，把实际完成结果交给 `std::move(writer).finish(completed)`。
调用方负责如实报告完成长度，并保证所有借出的指针和视图在发布后都不再被使用。
如果无法约束可写别名的寿命，使用普通缓冲的复制冻结路径。

| 完成结果 | 写入器行为 |
| --- | --- |
| `pending` | 返回该错误，保留写入区与预算，可在后端实际结束时再次调用 |
| 长度在容量内 | 发布对应前缀，不复制载荷。长度为零时释放整块并返回空缓冲 |
| 超过容量 | 丢弃写入内容，归还额度并返回 `invalid_argument` |
| 后端失败或确认取消 | 丢弃写入内容，归还额度并传递错误 |

终态只能提交一次。已移走或已消费的写入器返回空写入区，再次提交返回 `invalid_argument`。
取消一次等待不代表后端已取消。即使最后一名等待者退出，也须保留操作和写入器直到后端确认结束。
参见[模拟后端与异步等待的集成测试](../../tests/async/runtime/write_completion_test.cpp)。

不可变值、构建器、路径和补丁见 [Data 参考](data.md)。

## 可调用对象

`caors::unique_function<R(Args...)>` 独占调用目标。它支持只移动的捕获、可变函数对象，以及用 `std::in_place_type<T>` 直接构造的不可移动目标。调用会转发实参、返回值和目标异常。对空句柄调用会触发 `CAORS_FATAL`。后备资源和保存目标代码的模块都须活过目标。[可调用对象公共头](../../include/caors/core/unique_function.h)

独占一块原始 PMR 存储可使用 `caors::memory_block`。分配、释放和移交所有权的示例见[裸内存句柄](memory.md#memory_block)。

同步临时存储可使用 `caors::arena_resource`，其作用域回滚、容量复用和上游释放规则见 [作用域 Arena](memory.md#作用域-arena)。

Events 的同步订阅可以拥有回调，也可以通过 `caors::delegate` 显式借用。嵌套广播、连接失效和迁移示例见[信号参考](events.md#signal)。

## 基础容器

每个基础容器可以独立包含。例如 `caors/containers/vector.h`、`caors/containers/string.h` 和
`caors/containers/unordered_map.h` 分别提供对应类型；`caors/containers/containers.h` 是可选聚合头。
包含字符串和动态数组各自的头文件后，可以直接写 `caors::vector<caors::string>`。这两个短名和 Containers 中的类型完全相同。
各容器默认使用 Runtime 的固定资源，可以显式传入分配器。字符串也可以用 `caors::make_string` 指定资源。

```cpp
std::pmr::monotonic_buffer_resource scratch;
caors::vector<int> values{caors::allocator<int>{scratch}};
auto text = caors::make_string(&scratch);
using names = caors::unordered_map<int, caors::string>;
names labels{names::allocator_type{scratch}};
caors::small_vector<int, 8> recent_values(scratch);
```

包含 `caors/containers/small_vector.h` 即可使用 `caors::small_vector<T, N>`。默认构造时可在对象内追加前 `N` 个元素，
溢出时通过绑定的标准 PMR 分配连续缓冲区。扩容、插入、收缩和交换都可能使引用和迭代器失效。
宿主与动态库须使用匹配的 C++ ABI，资源须活过借用它的容器和元素。复制、移动与交换规则见[容器分配规则](memory.md#容器分配规则)。

Meta 将它识别为顺序容器，类型身份包含元素类型和内联容量，例如
`caors.small_vector<int,8>`。JSON 和 MessagePack 只保存元素序列，不保存容量或当前存储模式。
是否在具体组件中替换普通 vector，仍需依据真实元素数量分布和基准结果决定。
