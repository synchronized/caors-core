<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Memory

本文档说明 CAORS 内存层的当前设计边界、已实现能力和后续扩展方向。当前实现仍处于基础阶段，聚合入口为 `caors/memory.h`。

## 普通堆

包含 `caors/memory/heap.h` 后，使用 `caors::heap_allocate(bytes, alignment, tag)` 分配原始存储。省略对齐时使用 `alignof(std::max_align_t)`，省略标签时使用 Tag0。对齐须为非零的二次幂，大小溢出或分配失败抛出 `std::bad_alloc`。零长度请求也返回可释放的指针，统计载荷为零。

普通堆的配对释放接口为 `caors::heap_deallocate(ptr)`，允许传入空指针。宿主和 DLL 链接同一 Runtime 时，任一方都可在其他线程释放；调用方须保证最后一次访问先于释放。普通堆和标准 PMR 各自使用配对的释放接口，统计均按原标签归属。

游戏可在宿主内定义全局 `operator new/delete`，将分配和释放分别委托给 `heap_allocate` 和 `heap_deallocate`。普通堆的载荷与标签索引直接使用平台对齐分配，即使首次登记长名称也能绕开宿主替换函数。各插件要共用此堆，可显式调用同一 Runtime 的堆接口；普通 `new` 的符号解析取决于平台与链接方式。[独立宿主测试](../../tests/installed_package/components/host_heap.cpp)

单个对象可使用 `caors::heap_create<T>(tag, args...)` 和 `caors::heap_destroy(ptr)`。构造抛出时自动释放存储。传给 `destroy` 的指针须指向原始完整对象并保留原始对象类型，相关模块代码须存活至析构结束。

## 固定 PMR 资源

包含 `caors/memory/default_resource.h` 后，调用 `caors::default_resource()` 获取进程内共享 Runtime 的默认标准 PMR 资源。它允许并发分配，地址在 Runtime 存活期间稳定。改变标准库默认 PMR 时，CAORS 仍使用同一资源。

`caors::allocator<T>` 默认使用该资源，也可通过引用或指针借用调用方的资源。普通复制构造容器选择库默认资源，指定分配器的复制使用指定资源，普通移动构造继承源资源。复制和移动赋值保留目标资源。交换容器要求资源等价。构造嵌套元素时使用标准 uses_allocator 协议，pair 的两个成员分别接收资源。声明见[分配器公共头](../../include/caors/memory/allocator.h)。

### 容器分配规则

`caors/containers/string.h` 提供 `caors::string` 和可指定分配器的 `caors::basic_string`。`caors/containers/containers.h` 提供 `vector`、`deque`、`list`、`map`、`set`、`unordered_map` 和 `unordered_set`，均在 `caors` 下。容器沿用标准模板参数顺序，默认使用 Memory 分配器；可显式指定其他满足标准协议的分配器。普通复制选择固定资源、赋值保留目标资源等规则适用于默认的 Memory 分配器。

`caors::small_vector<T, N>` 使用同一 Memory 分配器。可传入标准 PMR 引用构造空容器，或在复制、移动、区间、初始化列表构造时显式传入 `allocator_type`。普通复制选择固定默认资源，普通移动继承源资源。复制和移动赋值都保留目标资源。不等价资源间的移动会在目标资源上逐元素构造，可能抛出异常。交换要求两端资源等价；若接管整个动态缓冲区，其中的嵌套元素可能继续借用原资源，原资源须活过这些元素。

### 标签与分配归属

`register_memory_tag(name)` 登记并复制名称，相同文本在同一 Runtime 内取得相同的 32 位编号。空名称对应默认标签 0。内存面板可调用 `memory_tag_name(tag)` 取得原始名称字节，标签 0 返回空视图。查询无需分配；视图借用当前 Runtime 的存储，新增标签或销毁登记时的输入字符串都不会使它失效。`resource(tag)` 返回该标签的稳定 PMR，宿主与 DLL 可共用。使用相同 Runtime 的两个标签资源等价，容器可以在满足其余标准前置条件时交换缓冲区。

宿主和插件共用一张标签表。默认可登记 1024 个自定义标签，每个名称最长 255 字节。游戏可以在启动时用 `set_memory_tag_limits({max_entries, max_name_bytes})` 调整。低于当前标签数或已登记的最长名称时返回 `invalid_argument`，并保留原设置。`memory_tag_table_statistics()` 在同一时刻读取这两项用量及上限。默认标签 0 和两个按完整名称预留的内建标签 `caors.string_name`、`caors.type_identity` 都有独立统计。三者均可在自定义额度为 `{0, 0}` 时取得，查询用量只计自定义标签。32 位编号扣除这三项后，最多可配置 4,294,967,293 个自定义标签。

固定的必需标签可在启动时用 `register_memory_tag()` 登记并缓存编号。首次登记需要复制文本和建立索引，分配失败抛出 `std::bad_alloc`，超过额度抛出 `std::system_error`，禁用异常的构建在必需登记失败时终止。已有名称在额度用尽后仍可取。

插件可用 `try_register_memory_tag()` 区分名额用尽（`std::errc::no_buffer_space`）、名称过长（`std::errc::value_too_large`）和可捕获的分配失败（`std::errc::not_enough_memory`）。失败不占用编号。插件可把错误返回给宿主，也可显式选用默认标签，此时分配会计入标签 0。

`statistics(tag)` 给出该标签的活动载荷字节、峰值以及分配和释放次数。两个次数均为 `std::uint64_t`，读到 `UINT64_MAX` 表示至少发生了这么多次。计数达到上限后仍可分配和释放，活动载荷字节继续更新。32 位 Web 宿主、运行库及插件须使用一致的 `memory_tag_statistics` 布局。用另一个标签资源释放，仍从原标签扣减；释放须使用原始字节数及对齐。跨线程读取为逐项采样，统计不包含内部头、对齐填充或标签登记表。字符串驻留的节点、桶及长文本使用 `caors.string_name` 标签。

## 设计目标

CAORS 内存层希望同时支持两类用法：

- 简单场景可以直接使用默认入口，例如 `caors::allocate()` / `caors::deallocate()`。
- 性能敏感或生命周期明确的模块可以显式传入 `memory_resource`，让不同系统使用不同分配策略。

这套设计接近标准库 allocator/resource 分层：资源负责分配策略，`allocator<T>` 和 CAORS 基础容器负责把资源接入对象与容器。
未指定资源的通用分配入口使用 Memory 的固定默认资源。

依赖方向固定为：

```text
memory/resource, memory/tracking, memory/debug_tracking
  -> 仅使用标准库容器

caors/containers 下的容器
  -> 依赖 memory_resource / allocator<T>

meta / serialization / object
  -> 默认使用 caors/containers 下的容器
```

因此底层 resource API 不返回 `caors::vector`、`caors::string` 这类上层容器；编辑器可通过 [Integration 的存活分配快照](#保存存活分配快照)持有记录和文本。

## 核心概念

### 文件组织

Memory 公共头文件平铺在 `include/caors/memory/`，可按需包含。

- `caors/memory/memory_resource.h` 定义标准 PMR 别名，`default_resource.h` 声明固定默认资源，`allocator.h` 提供 STL 分配器。
- `caors/memory/memory_tag.h` 提供内存标签和统计，`heap.h` 提供普通堆的分配与释放接口。
- `caors/memory/resource.h` 提供回调后端和 `make<T>()` / `destroy<T>()`。
- `caors/memory/tracking.h`：`tracking_resource` 和基础统计快照。`tracking_resource::reset_statistics()` 在分配和归还静止期清空累计项，保留当前用量并用它重设峰值。并发读取的字段各自独立。普通与调试资源的分配、释放次数和累计字节均按 64 位分别计数，达到上限后保持最大值。当前和峰值字节仍用 `size_t`。
- `caors/memory/debug_tracking.h`：`debug_tracking_resource`、存活分配记录和调试统计。
- `caors/memory/debug_tools.h` 提供借用文本的记录数组，`caors/integration/memory_containers.h` 提供拥有文本的存活分配快照。
- `caors/memory/arena_resource.h`：作用域 Arena、嵌套回滚作用域与线程临时资源，按需直接包含。
- `caors/memory/memory_budget.h`：字节预算与预算凭证，支持跨线程归还。
- `caors/memory/fixed_block_pool.h`：固定块池策略资源。
- `caors/memory/size_class_pool.h`：面向中小型混合分配的分级块池策略资源。
- `caors/memory/memory_block.h`：Memory 拥有的裸内存句柄与分配函数，按需直接包含。
- `caors/memory/unique_ptr.h`：可保存运行期销毁回调的 `erased_deleter<T>` 和
  `caors::unique_ptr<T>`。
- `caors/memory.h`：内存模块聚合入口，汇集 memory 目录下的公共接口。

实现文件也按相同职责拆分在 `src/caors/memory/`；共享的内部对齐、溢出检查、默认资源解析等工具保留在私有头 `src/caors/memory/internal.h`。

### memory_resource

包含 `caors/memory/memory_resource.h` 即可使用 `caors::memory_resource`。该类型是 `std::pmr::memory_resource` 的别名。CAORS 内存、Meta、对象、序列化和任务 API 可直接接收外部标准 PMR。

调用者可以直接使用某个资源：

```cpp
caors::memory_resource& resource = caors::default_resource();
void* ptr = resource.allocate(128, 64);
resource.deallocate(ptr, 128, 64);
```

也可以通过全局入口并显式指定资源：

```cpp
void* ptr = caors::allocate(128, 64, &resource);
caors::deallocate(ptr, 128, 64, &resource);
```

标准 PMR 的 `allocate(bytes, alignment)` 要求非零的二次幂对齐，分配失败可抛出异常。释放时传回原大小、原对齐和与分配方等价的资源。向外部 PMR 发出的零字节请求在释放时也传零。CAORS 的 `caors::allocate()` 和 `caors::allocate_block()`在进入 PMR 前检查对齐。

固定块池、分级块池和调试资源提供专用尝试分配入口。`caors::try_allocate_block()` 在对齐无效或标准资源抛出分配异常时返回空句柄。关闭异常的构建中，上游 PMR 的致命分配失败会终止进程。

### 系统资源

`caors::default_resource()` 返回 CAORS 的 Tag 0 PMR，分配会计入该标签。需要显式选择标准库的原始系统资源时，可传入 `std::pmr::new_delete_resource()`。

### callback_memory_resource

`callback_memory_resource` 是回调适配器。

它不直接决定底层如何分配，而是把分配和释放请求转发给调用方提供的函数指针：

```cpp
caors::callback_memory_resource resource(&allocate_fn, &deallocate_fn, user_data);
```

它适合临时接入外部分配器或已有系统，例如：

- jemalloc
- mimalloc
- rpmalloc
- 引擎已有 allocator
- 自定义 arena / pool

如果未来 CAORS 提供专用 `jemalloc_memory_resource` 或 `mimalloc_memory_resource`，`callback_memory_resource` 仍然可以作为低成本扩展点保留。

### 固定默认资源

需要默认资源的引用时使用 `caors::default_resource()`，需要指针时使用 `&caors::default_resource()`。

在分配点显式注入资源。注册表使用 `meta::registry_options::internal_resource`，JSON DOM 使用 `json::parse(text, options, resource)`。需要跨作用域释放裸内存时，可使用记录原资源的 `memory_block`。

```cpp
caors::tracking_resource tracking{&caors::default_resource()};
auto storage = caors::allocate_block(128, 64, &tracking);
```

跟踪资源须活过使用它的分配。手动释放时须提供匹配的资源、大小和对齐。

### memory_block

包含 `caors/memory/memory_block.h` 后，使用 `caors::memory_block` 独占一块裸内存。它保存 `ptr`、`size`、`alignment` 和分配时解析到的
`memory_resource*`，析构或 `reset()` 时会用同一个资源释放内存，不再读取当前默认资源：

```cpp
caors::tracking_resource tracking(&caors::default_resource());

caors::memory_block block = caors::allocate_block(128, 64, &tracking);
// block 析构时自动调用 tracking.deallocate(ptr, 128, 64)
```

如果需要不抛异常的路径，可以使用 `caors::try_allocate_block()`。分配失败或非法对齐时返回空句柄：

```cpp
caors::memory_block block = caors::try_allocate_block(128, 64, &tracking);
if (!block) {
  // 分配失败
}
```

调用 `release()` 会清空句柄并交出完整分配描述。资源须活到接收方完成释放。

```cpp
auto released = block.release();
if (released.data)
  released.resource->deallocate(released.data, released.size, released.alignment);
```

推荐规则：

- 普通代码需要持有裸内存时优先使用 `memory_block`。
- 只有在实现底层 resource、对接外部 C API 或确实需要手动生命周期时，才直接使用
  `allocate()` / `deallocate()`。
- `memory_block` 不构造对象；对象生命周期仍应使用 `make<T>()` / `destroy<T>()` 或
  `caors::make_unique<T>()`。

### 内部全局分配策略

进程寿命的索引固定使用系统资源。测量单个注册表、解析操作或结果值的分配时，向目标显式传入跟踪资源。各域的默认来源见[生命周期资源入口](#生命周期资源入口)。

### 基础容器适配

包含 `caors/containers/containers.h` 后，使用默认分配器的容器可在分配器参数位置直接传入资源引用或指针。
容器借用资源，资源须活过容器及其分配的存储。以下示例使用 `<memory_resource>` 中的资源。

```cpp
std::pmr::monotonic_buffer_resource pool;
caors::vector<int> values(100, pool);
caors::string name("player", &pool);
caors::unordered_map<int, caors::string> names(pool);
names.try_emplace(1, "player");  // 内层字符串也使用 pool
```

优先用圆括号指定资源。若元素也能接收资源指针，花括号会优先匹配元素列表，带数量的构造还可能匹配填充值。
此时可用 `caors::allocator{&pool}` 明确选择分配器。它推导为 `caors::allocator<std::byte>`，转换元素类型时保留资源。

```cpp
using pointers = caors::vector<caors::memory_resource*>;
pointers empty(&pool);                         // 空容器，借用 pool
pointers one{&pool};                           // 一个元素，容器使用默认资源
pointers slots(2, caors::allocator{&pool});    // 两个空指针，借用 pool
```

类型为 `memory_resource*` 的空指针传给分配器时选择固定默认资源。需要默认资源时可直接默认构造容器。
避免将裸 `nullptr` 传给字符串构造函数，它可能匹配字符指针重载。

容器使用 [容器分配规则](#容器分配规则)的复制、移动和交换规则。需要保留源资源的独立副本时，显式传入分配器，例如 `caors::vector<int> copy(source, source.get_allocator());`。

`caors::make<T>(resource, ...)` 会使用标准 uses-allocator construction 构造对象。对
`caors::vector<T>`、`caors::string`、`caors::unordered_map<K, V>` 等 allocator-aware 类型，传入的
`memory_resource` 会转换成对应 `caors::allocator` 并传给对象构造函数；`caors::allocator<T>`
在构造容器元素时也会继续使用同样规则，因此 `caors::vector<caors::string>` 这类嵌套
allocator-aware 类型可以继续向内传播资源。

CAORS 不会调用 `std::pmr::set_default_resource()`，避免库代码修改进程级全局状态。

### 标准 PMR 互操作

标准 PMR 和 CAORS 容器可直接使用同一个底层资源。资源由调用方借用，必须活过容器及所有尚未释放的分配。

```cpp
#include <caors/memory/memory_block.h>
#include <caors/memory/tracking.h>
#include <memory_resource>
#include <vector>

int main() {
  std::pmr::unsynchronized_pool_resource pool;
  caors::tracking_resource tracked{&pool};
  std::pmr::vector<int> values{&tracked};
  values.push_back(42);
  auto block = caors::allocate_block(128, 64, &pool);
  return block && values.front() == 42 ? 0 : 1;
}
```

自定义资源直接派生自 `std::pmr::memory_resource`，覆盖 `do_allocate`、`do_deallocate` 和 `do_is_equal`。分配失败时按 PMR 契约报告错误，例如抛出 `std::bad_alloc`。按实例区分的资源在 `do_is_equal` 中比较地址。线程安全与跨线程释放能力取决于底层资源。

### caors::unique_ptr

`caors::unique_ptr<T>` 是 `std::unique_ptr<T, caors::erased_deleter<T>>` 的别名。
默认删除器使用普通 `delete`。业务工厂用指定资源创建对象时，删除器可以保存匹配的销毁回调。

`caors::make_unique<T>(resource, ...)` 会使用指定 `memory_resource` 构造对象，并让返回的
`caors::unique_ptr<T>` 保存匹配销毁回调。

这个类型主要服务于需要资源托管的 owning pointer 字段，包括普通字段反序列化和普通类多态反序列化：

```cpp
struct scene {
  caors::unique_ptr<actor> owner;
};
```

如果字段使用普通 `std::unique_ptr<T>`，序列化层仍可按默认 `new/delete` 路径构造对象，但不能把
`memory_resource` 构造出的对象安全交给默认 deleter。需要资源托管时，应显式使用
`caors::unique_ptr<T>`。

### Guard 与填充调试

`debug_tracking_resource` 默认在每个用户分配前后放置 16 字节 guard，并在释放时检查是否被修改。
它还会使用固定字节模式填充分配和释放的用户区域，帮助定位未初始化读取和释放后使用：

```cpp
caors::memory_debug_options options;
options.guard_size = 32;
options.allocation_fill_pattern = std::byte{0xCD};
options.deallocation_fill_pattern = std::byte{0xDD};

caors::debug_tracking_resource debug(
    &caors::default_resource(), options);
```

可以通过统计分别观察前越界和后越界：

```cpp
const auto stats = debug.debug_statistics();
std::size_t front_errors = stats.front_guard_corruption_count;
std::size_t back_errors = stats.back_guard_corruption_count;
```

需要接入日志或断点系统时，可以设置非拥有诊断回调。回调在内部记录锁之外执行，并且必须
`noexcept`：

```cpp
debug.set_violation_callback(
    [](const caors::memory_debug_violation& violation, void*) noexcept {
      // 根据 violation.kind、allocation 和调用方释放参数记录诊断。
    });
```

重要边界：

- guard 损坏、释放参数不匹配和非法释放分别统计；
- 即使 guard 损坏，上游仍使用内部保存的原始指针、大小和对齐安全释放；
- `guard_size == 0` 会关闭 guard 和对齐 padding，但分配/释放填充仍可独立启用；
- 关闭 `fill_on_allocate` 或 `fill_on_deallocate` 可以避免对应的完整 payload 扫描；
- 该资源只适合显式开发和测试路径，普通 resource 与未使用该资源的 Release 路径没有新增开销；
- guard 只能在释放时发现边界损坏，不能替代 ASan，也不能保证检测越过整个 guard 的大范围写入；
- 诊断回调和 options 不拥有其中的外部对象，调用方必须保证相关生命周期。

### 容器依赖边界

基础容器使用 `caors/memory/allocator.h` 和 Memory 的 PMR 接口。使用资源接口时直接包含 `caors/memory/resource.h`。需要遍历
memory 内部调试记录时，底层 `debug_tracking_resource` API 使用 callback：

```cpp
debug.for_each_live_allocation(
    [](const caors::memory_debug_record& record, void* user_data) {
      // 直接消费 record，不要求 memory 层构造容器。
    },
    nullptr);
```

### 保存存活分配快照

内存面板要在场景释放或插件卸载后继续显示采集时的标签、文件名和函数名，可以链接 `caors::memory_containers` 并包含 `caors/integration/memory_containers.h`。保留一份快照，每次成功刷新后再更新面板。

```cpp
caors::integration::live_allocation_snapshot snapshot{editor_resource};
if (snapshot.refresh(scene_resource)) {
  for (const auto& allocation : snapshot.records())
    show_allocation(allocation);
}
```

`editor_resource` 须活过快照。选用独立输出资源，面板自身的缓冲就不会进入场景的分配统计。快照拥有每条记录及其文本，`ptr` 仅用于显示采集时的地址。记录视图有效至下次成功刷新或快照销毁。源分配的标签须在采集期间可读，插件须等采集结束才能卸载。

`refresh` 先量取容量，在源索引锁外分配，随后最多尝试三次填充。成功结果来自同一次加锁遍历。容量持续增长或超过容器上限时返回 `false`；输出资源抛出的分配异常向上传播。两种失败均保留上次成功结果。

固定缓冲可直接调用 `debug.copy_live_allocations(records)`，返回本次读取的存活数。缓冲不足时保持原样。这个入口和已有的 `caors::collect_live_allocations(debug)` 都借用原标签及源码位置文本。[可运行示例](../../examples/memory/debug_tracking.cpp)

## 分层模型

后续内存系统可以按职责分成三层。

### backend resource

后端资源负责真正向系统或第三方库申请内存。

当前已实现：

- `caors::default_resource()`
- `callback_memory_resource`

未来可能增加：

- `jemalloc_memory_resource`
- `mimalloc_memory_resource`
- `rpmalloc_memory_resource`

### strategy resource

策略资源负责改变内存组织方式，通常会从某个上游资源拿较大的内存块，再自行管理。

当前已实现：

- `caors::arena_resource`：按块增长，支持批量复用和同步嵌套操作的回滚。
- `fixed_block_pool`：固定块池，适合同尺寸对象频繁创建和销毁。
- `size_class_pool_resource`：分级块池，适合多种中小尺寸的频繁分配和释放。

### size_class_pool_resource

`size_class_pool_resource` 把中小型请求向上取整到二次幂尺寸等级，并在各等级内复用 chunk 中的空闲块。
默认池化 16–4096 字节，每个 chunk 最多包含 64 个块，并以 4 KiB 为目标容量按 class 尺寸缩放。
超过最大尺寸或超过池对齐能力的请求会直接回退到上游资源，不会被拒绝：

```cpp
caors::size_class_pool_options options{};
options.largest_block_size = 4096;
options.blocks_per_chunk = 64;

caors::size_class_pool_resource pool{options, &caors::default_resource()};
caors::vector<int> values{caors::allocator<int>{&pool}};
```

该资源不保存逐分配 header，释放时根据调用方传回的大小和对齐重新计算尺寸等级。因此释放参数必须与
分配时一致；需要诊断错误释放时，应在池外组合 `debug_tracking_resource`。实例本身不保证线程安全，适合
线程局部或由更高层同步保护的场景。销毁或调用 `release()` 前不得仍有池内存活分配。

统计区分池化请求、上游回退、chunk 申请、请求字节、class 容量和保留容量。请求字节与 class 容量之差
可用于观察当前内部碎片；若要观察池向上游产生的所有真实分配，继续在上游组合
`tracking_resource`。

### 字节预算

需要限制缓冲扩容和冻结复制的峰值时，可直接使用[按容量限制字节缓冲](core.md#按容量限制字节缓冲)，
避免给同一份载荷再手动申请一份额度。

并发加载资源时，可以用 `caors::memory_budget` 限制在途任务预留的总字节数。
`try_reserve(bytes)` 成功后，将返回的 `reservation` 移入任务，凭证析构时归还额度。
额度不足返回空凭证，零字节申请始终成功。凭证可以活过预算对象。
[字节预算公共头](../../include/caors/memory/memory_budget.h)

`set_limit(bytes)` 可以随时调高或降低上限。降额不撤销已有凭证。
例如已占用 80 字节时将上限降到 64，`snapshot()` 会返回 `limit=64`、`used=80`、
`available=0`、`overcommitted=true`。归还 16 字节后不再超额，但仍没有可用额度。
只有归还更多额度或调高上限后，才可能接纳新的正额度申请。

申请、归还、调整和读取通过同一把互斥锁同步。同步申请不排队等待额度，也不保证公平。
需要挂起任务等待额度时，使用[异步字节预算](tasks.md#异步字节预算)。
需要同时判断多个字段时，使用一次 `snapshot()`。分别调用 `limit()` 和 `used()`
可能读到不同时刻的值。快照不锁定将来的额度，以实际申请结果为准。

同时需要多份预算时，在一次尝试中逐项申请。任意一项失败就释放本轮已取得的凭证，
保留任务原有的凭证，随后按业务策略重试或返回失败。其他线程可能看到中间占用，
不要持有部分新额度等待余下额度。

场景在接收加载任务时先调用 `try_reserve(bytes)`，再将凭证移入任务。卸载时由场景关闭任务入口，并与并发提交同步。此前接纳的任务可以完成或取消，凭证随任务销毁而归还；提交被拒绝时也要释放凭证。预算对象只负责核算字节，在途任务如需分阶段追加额度，由场景的同一入口决定是否接纳。

### 作用域 Arena

`caors/memory/arena_resource.h` 提供 `caors::arena_resource` 和 `caors::arena_scope`。Arena 借用上游 PMR，默认使用 Memory 的 Tag 0。可传入初始容量，也可传入一段由调用方保活的可写字节缓冲区。借用缓冲区优先用于分配，容量或对齐不足时才向上游申请新块。增长保持已有分配的地址稳定。

```cpp
std::array<std::byte, 1024> buffer;
caors::arena_resource scratch{buffer};
{
  caors::arena_scope scope{scratch};
  caors::vector<int> ids{caors::allocator<int>{scratch}};
  ids.resize(512);
} // 先析构容器，再回滚到进入作用域时的位置。
scratch.release(); // 归还上游块，buffer 仍属于调用方。
```

| 操作 | 有效范围和容量 |
| --- | --- |
| `mark()` / `rewind(mark)` | 同一实例、同一线程内按后进先出顺序回滚。标记前的数据继续有效，增长块留给下次使用。 |
| `reset()` | 清零全部已用空间，保留容量。适合在同一实例中重复相同负载。 |
| `release()` | 清空已用空间并归还全部自有块。借用的初始缓冲区可以再次使用。 |

回滚只回收存储，对象须在回滚前析构。调用 `reset()` 或 `release()` 前须结束所有标记。大块也会保留到 `release()` 或析构，长期空闲时可显式归还。`caors::thread_scratch()` 返回每线程复用的 Arena，在线程退出时释放。临时存储限同步使用，返回对象和跨线程或跨挂起点的任务需要自己的资源。

### strategy resource 统计

Arena 和两种池均提供独立的 `statistics()` 快照和 `reset_statistics()`。

- `caors::arena_resource_statistics`：已用字节（含对齐填充）、自有块数量、峰值和回滚、重置、释放次数。上游实际保留字节可用 `tracking_resource` 观察。
- `fixed_block_pool_statistics`：使用/空闲/总块数、chunk、分配/归还、拒绝请求、上游失败和 release。
- `size_class_pool_statistics`：池化/回退请求、chunk、请求/class 使用字节、峰值和保留容量。

统计在 Debug/Release 均可用，并使用普通整数；它不会改变这些策略资源本身“非线程安全”的约束。
`reset_statistics()` 只清零累计事件计数，把峰值重置为当前水位，不释放资源内容。策略资源内部水位用于观察
chunk 或 block 的实际使用情况；需要逐地址泄漏、标签和错误释放诊断时，仍应使用
`debug_tracking_resource`。

process、Registry、scratch 与 result/user 四个域的统一统计口径和当前 Release 基线见
[`benchmarks/results/2026-08-05-memory-domain-observability.md`](../../benchmarks/results/2026-08-05-memory-domain-observability.md)。
普通 `tracking_resource` 无法观察 system allocator 内部碎片，文档和 benchmark 不使用
“累计分配字节减当前存活字节”伪造碎片率。

### wrapper resource

包装资源不一定改变底层分配策略，而是在另一个资源外面增加能力。

当前已实现：

- `tracking_resource`：记录分配次数、释放次数、累计字节数、当前使用字节数和峰值使用字节数。
- `debug_tracking_resource`：记录存活分配、标签、调用位置、非法释放和释放参数不匹配。

暂不默认提供同步包装器。默认系统资源、jemalloc、mimalloc 这类后端应由后端自身负责线程安全和线程局部优化；对 strategy resource 强行套锁容易变成负优化。

示例组合：

```text
caors::allocate()
  -> default_resource
  -> tracking_resource
  -> size_class_pool_resource
  -> caors::default_resource()
```

### debug_tracking_resource

`debug_tracking_resource` 是调试用包装资源。它比 `tracking_resource` 更重，会维护一张存活分配表，因此更适合开发期、测试期和问题排查，不建议默认放进热路径。

推荐通过 `allocate_debug()` 捕获调用点和标签：

```cpp
caors::debug_tracking_resource debug(&caors::default_resource());

void* ptr = debug.allocate_debug(128, 64, "temporary-buffer");

debug.for_each_live_allocation(
    [](const caors::memory_debug_record& record, void*) {
  // record 中包含 ptr、size、alignment、label、file_name、function_name、line 和 column。
    },
    nullptr);

caors::vector<caors::memory_debug_record> records = caors::collect_live_allocations(debug);

debug.deallocate(ptr, 128, 64);
```

调试资源在成功登记分配或归还已登记的块后，通过 `set_event_observer` 通知操作种类、登记大小与对齐。回调在索引锁外同步执行，可查询存活记录。仅在没有在途分配、释放和回调时安装或注销；多个线程可并发调用同一观察器。同一线程在回调内再次分配或释放时，各个已安装观察器的资源仍独立记账，嵌套通知累计到对应资源的 `dropped_events()`。[接入 Diagnostics](diagnostics.md#把分配事件写入日志)

如果通过普通 `allocate()` 入口使用 `debug_tracking_resource`，资源仍会记录存活分配、大小和对齐，但不会有调用点标签。

释放时如果找不到对应记录，资源会把它计入 `invalid_deallocation_count`，并且不会继续转发到底层后端，避免重复释放或野指针释放继续破坏堆。释放传入的 size 或 alignment 与原始记录不一致时，会计入 `mismatched_deallocation_count`，并使用原始记录释放上游内存。

## 线程安全

不同线程可以同时使用固定系统资源。显式注入的资源由其自身决定并发约束。例如，同一 `caors::arena_resource` 的分配和回滚需要在所属线程上依次进行；资源必须活过所有借用方。

## 生命周期资源入口

CAORS 按数据的实际生命周期区分四类内存域：

| 内存域 | 典型数据 | 生命周期与释放 | 默认来源 |
|---|---|---|---|
| process | 身份表、字符串驻留表 | 随进程结束 | `caors::resource(tag)`，分别计入 `caors.type_identity` 和 `caors.string_name` |
| Registry | 本代的类型记录、属性、方法和 capability | 属于本代 Registry | `registry_options::internal_resource` |
| scratch | 参数转换、reader/writer 帧、解析暂存和单次查询工作区 | 同步调用结束时通过 scope 回滚；不得逃逸 | 显式资源或 `caors::thread_scratch()` |
| result/user | 返回容器、DOM、拥有型值和调用方对象 | 由返回值或所属子系统决定 | 显式 `result_resource`，为空时由具体 API 解析默认资源 |

资源指针均为非拥有引用。保存 allocator、容器、registry、返回值或异步状态的对象，不得比对应资源存活
更久。scratch 只适合同步、栈式嵌套工作；返回值、registry 数据和异步任务不得引用 scratch 内存。

宿主持有独立的 `meta::registry`，通过 `meta::registry_options::internal_resource`
指定各自的内存资源。类型标识、能力标识和 `string_name` 仍由宿主和插件在进程内共享。

## 当前已实现能力

- 统一抽象：`memory_resource`
- STL 适配：`allocator<T>`
- 基础容器：`string` / `vector` / `hash_map` / `hash_set`
- 对象入口：`make<T>()` / `destroy<T>()`
- 回调后端：`callback_memory_resource`
- 统计包装：`tracking_resource`
- 调试包装：`debug_tracking_resource`，支持存活记录、guard、分配/释放填充和违规回调
- 作用域临时策略：`caors::arena_resource` / `caors::arena_scope` / `caors::thread_scratch()`
- 固定块策略：`fixed_block_pool`
- 分级块策略：`size_class_pool_resource`
- 固定默认资源入口：`caors::default_resource()`
- 全局分配入口：`allocate()` / `deallocate()`
- 基础对齐分配
- 基础配置常量：`caors::config::default_new_alignment` / `caors::config::has_exceptions`

## 运行期槽位句柄

`caors::slot_map<T>` 使用指定的 PMR 资源，默认使用 CAORS 固定资源。每次构造通过同一个 Runtime 取得独立编号。用 `emplace` 原位创建对象并保存返回的句柄，稍后用 `get` 借用对象，或用 `erase` 删除。删除、清空、同址重建以及误传另一张表的句柄均可检测，查询失效句柄返回空指针。移动构造把已有句柄转交目标表；源表再次插入会取得新编号。共享模块应链接同一 Runtime。句柄仅在本次 Runtime 寿命内有效。

容器扩容和删除可能移动元素，需要长期引用时保存句柄，使用时重新查询。元素须支持无异常移动构造、移动赋值及析构，写操作和借用由调用方同步。[公共接口](../../include/caors/containers/slot_map.h)

## 在场景边界回收池内存

`fixed_block_pool::trim()` 与 `size_class_pool_resource::trim()` 返回实际归还的完整 chunk 数。仍有活跃块的 chunk 留在原处，上游直配的块仍按原参数归还。调用期间独占内存池。适合在卸载场景或结束批次时主动调用，日常分配与释放保持原有路径。

回收按地址整理 chunk 链和空闲链，对每条池链的成本为 O(C log C + F log F)，其中 C 为 chunk 数、F 为空闲块数。使用 O(log C + log F) 调用栈空间，整个过程无需申请堆内存。回收后空闲块复用的地址顺序可能改变。

## 相关入口

- 可运行示例位于 `examples/memory/`，示例组织规则见 [examples/README.md](../../examples/README.md)。
- 行为测试位于 `tests/memory/`，测试组织规则见 [tests/README.md](../../tests/README.md)。

## 任务内虚拟 arena

`caors::virtual_arena` 可供一个任务的多个 PMR 容器共用，资源对象须比容器活得更久。创建空 arena 后调用 `reserve(bytes)` 取得连续地址，检查成功后即可把 `&arena` 交给 `std::pmr::vector`。分配时自动提交所需页面，单个容器重新分配仍遵循其自身的指针失效规则。区域和容器的跨线程使用由宿主同步。

`try_allocate(bytes, alignment)` 返回地址或具体错误码，零字节按一字节处理。容量不足或对齐参数无效时仍可尝试较小的合法请求。PMR 容器遵循项目已有的分配失败策略：支持异常时抛出 `std::bad_alloc`，禁用异常时终止；需要显式处理分配错误时用 `try_allocate`。

先销毁容器并结束借用，再用 `reset()` 清零游标以复用已提交页面。可随后调用 `trim()` 归还完整空闲尾页。系统页操作失败后，`can_allocate()` 返回 false，已有对象仍可使用和析构。最终由持有者调用 `release()` 或通过析构释放整段地址。Web 等无后端的目标在预留时返回 `not_supported`。[公共头](../../include/caors/memory/virtual_arena.h) · [平台释放语义](platform.md#虚拟地址区域)

下面的批处理将任务内存限制在预留范围内，先结束容器寿命，再检查整段释放结果。示例使用启用异常的构建。

```cpp
caors::result<void, std::error_code> run_batch() {
  caors::virtual_arena scratch;
  if (auto r = scratch.reserve(64 * 1024); !r)
    return r;
  try {
    std::pmr::vector<int> ids(&scratch);
    ids.resize(128);
    // 在此处理任务数据。
  } catch (const std::bad_alloc&) {
    return caors::unexpected{std::make_error_code(std::errc::not_enough_memory)};
  }
  return scratch.release();
}
```
