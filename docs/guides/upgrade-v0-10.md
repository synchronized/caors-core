<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 从 v0.9.0 升级到 v0.10 开发版

本指南面向已有 v0.9.0 游戏或插件的维护者。下面的迁移表以 v0.9.0 标签和当前开发分支的公共头为准。[版本范围](../versions/v0.10.0.md)

## 重新配置宿主和插件

将本次构建安装到新的前缀，用该前缀的 `caors_DIR` 配置游戏、工具及插件的构建目录。原先链接聚合目标 `caors::caors` 的工程可继续使用该目标。只需要部分功能的目标可按组件声明依赖，例如游戏只用堆和容器时，在创建 `game` 目标的 CMake 工程中写入以下两行。

```cmake
find_package(caors CONFIG REQUIRED COMPONENTS memory containers)
target_link_libraries(game PRIVATE caors::memory caors::containers)
```

重新编译宿主和所有使用 CAORS 类型的模块，插件与宿主共同使用同一份共享 Runtime。32 位 Web 的 `memory_tag_statistics` 中两项累计次数均已扩为 64 位，Web 应重新编译静态模块并链接最终程序。[构建与安装](build.md) · [Web 接入](emscripten.md)

## 直接调用模块注册函数

`meta::registration_fn`、`registry.add_registration(fn)` 和 `registry.run_registrations()` 已移除。原先收集的每个 `fn` 现在由宿主在预期的启动或模块加载阶段按顺序调用 `fn(registry)`，并检查返回的错误；原先依赖队列屏蔽重复函数的宿主需要自行保证每个模块只登记一次。

`registry.init()` 已移除。后续还要登记时用 `validate()` 做中途校验，准备进入只读阶段时直接调用 `freeze()`。使用 `registry_builder` 的宿主仍通过 `build()` 完成冻结。[显式初始化](type-registration.md#显式初始化)

## 创建反射拥有值

将 `meta::any::from(value)` 改为 `meta::make_any<T>(value)`，其中 `T` 是要保存的原生类型。将 `meta::any::default_construct(type)` 改为 `meta::make_any(type)`。原先在末尾传入的存储资源移到实参开头，并加上 `std::allocator_arg`。[拥有原生对象](../reference/meta-values.md#拥有原生对象)

## 构造存档文本

将直接从字符串构造 Data 值的调用改为 `auto name = caors::data::value::text(input);`。先检查 `name`，再把成功值传给记录或映射；非法编码可在创建时反馈给输入方。[Data 文本与字段名](../reference/data.md)

## 替换已迁移的公共头

表内路径均从 `caors/` 起算。只在对应的头文件和类型上修改旧模块限定名。Core 仍提供 `core/delegate.h`、`core/owned_object.h` 等入口。

| v0.9.0 的入口 | v0.10 开发版的入口 | 调用方要改的地方 |
| --- | --- | --- |
| `base/heap.h` | `memory/heap.h` | `base::allocate/deallocate` 改为 `memory::heap_allocate/heap_deallocate`。单对象的 `base::create/destroy` 改为 `memory::heap_create/heap_destroy`。分配与释放成对迁移。 |
| `base/memory_resource.h` | `memory/memory_resource.h`、`memory/default_resource.h`、`memory/memory_tag.h` | 按需包含 PMR 类型、默认资源或标签接口，使用 `caors::memory` 下的名字。 |
| `base/allocator.h` | `memory/allocator.h` | 使用 `caors::memory::allocator<T>`。 |
| `base/containers.h` 及该目录下的 `string.h`、`vector.h`、`small_vector.h`、`deque.h`、`list.h`、`map.h`、`set.h`、`unordered_map.h`、`unordered_set.h` | `containers/` 下的同名头 | 容器位于 `caors::containers`。`caors::string`、`caors::vector<T>` 可继续使用。 |
| `base/compiler_type_name.h`、`base/guid.h`、`base/string_name.h`、`base/type_id.h` | `identity/` 下的同名头 | 使用 `caors::identity`。根命名空间仍提供 `caors::guid`、`caors::string_name`、`caors::type_id_of<T>()`。 |
| `core/type_name.h`、`core/type_guid.h` | `identity/type_name.h`、`identity/type_guid.h` | 自定义类型的 `type_name_traits` 和 `type_guid_traits` 特化移到 `caors::identity`。 |
| `core/arena_resource.h`、`core/memory_block.h`、`core/resource_budget.h` | `memory/arena_resource.h`、`memory/memory_block.h`、`memory/memory_budget.h` | 使用 `caors::memory`；字节预算类型改名为 `memory_budget`。 |
| `core/value/` 下的 `value.h`、`builder.h`、`numeric.h`、`path.h`、`patch.h`；`core/identified_sequence.h` | `data/` 下的同名头 | 值、路径、补丁和稳定身份序列使用 `caors::data`。 |
| `core/connection.h`、`core/signal.h`、`core/sink.h` | `events/` 下的同名头 | 连接、信号和订阅视图使用 `caors::events`。 |
| `registration.h`、`registration/{type_builder,enum_builder,batch}.h` | `meta/registration.h`、`meta/registration/` 下的同名头 | 将 `caors::registration::` 改为 `caors::meta::registration::`。[类型注册](type-registration.md) |
| `meta/method_registration.h` | `meta/registration/method_options.h` | 直接包含旧头的调用方更新路径。`meta::registration::parameter_name` 与 `default_argument` 的调用方式相同。 |
| `math/registration.h`、`registration/math.h`、`serialization/math_records.h` | 编辑反射用 `integration/math_meta.h`，数学存档用 `integration/math_serialization.h` | 编辑器请求 `math_meta`，在构建注册代时调用 `caors::integration::register_math_types(builder)`。需要恢复原生数学对象的游戏请求 `math_serialization`，每代调用一次 `caors::integration::register_math_records(builder)`。[数学登记与存档](../reference/math.md) |

## 核对游戏侧行为

- **查询反射类型**时，将 `caors/meta/query.h` 改为 `caors/meta/resolve.h`。游戏通过冻结代的 `resolve<T>()` 取得原生或已登记视图，用 `resolve(guid)` 查找存档中的已登记类型。注册代码将 `meta::find<T>(registry)`、`meta::find(registry, key)` 和 `meta::is_a(registry, id, base)` 分别改为 `registry.find_type<T>()`、`registry.find_type(key)` 和 `registry.is_a(id, base)`。直接包含过 `caors/meta/member_range.h` 来遍历基类或嵌套类型的代码改为包含 `caors/meta/type.h`。[类型查询](../reference/meta.md)
- **查询直接基类**时，将 `type.parent()` 和 `type.parent_id()` 改为 `const auto bases = type.bases();`。原来要求唯一基类的代码先判断 `bases.size() == 1`，再用 `bases.front()` 或 `bases.front().id()`。展示多继承关系时遍历整个范围。曾调用这两个旧接口的宿主和插件需要重新编译。
- **选择构造或工厂签名**时，包含 `caors/meta/construction.h`，将 `type.find_construction(source, args)` 改为 `auto match = type.constructions().match(source, args);`。成功后用 `match.value().invoke(...)` 调用，需单独处理歧义时用 `match.is_ambiguous()`。将依赖连续存储的 `std::span<const construction>` 或 `.data()` 改为遍历 `type.constructions()`，需要保存单个签名时按值复制。宿主与插件须随 Runtime 一起重编译。
- **生成 GUID** 时，`guid::v4()` 从 `std::optional<guid>` 改为 `result<guid>`。`string_name::try_intern(text)` 同样使用默认错误类型，返回 `result<string_name>`。失败时可直接传回 `error()`，标准库调用方用 `error().code()` 取得原始分类和值。`string_name::set_limits()` 直接返回 `caors::error`，需要标准错误码时调用其 `code()`。
- **跨插件使用同一个自定义 C++ 类型**时，由宿主调用 `declare_shared_type<T>()` 签发类型键，插件在首次取得该类型编号前调用 `bind_shared_type<T>(key)`。仅登记供插件自己使用的类型可保持私有。[插件接入](plugin-integration.md)
- **查看内存面板**时，单个标签的分配次数和释放次数读到 `UINT64_MAX` 均表示至少这么多次。计数到顶后，游戏仍可继续分配和释放。[标签统计与额度](../reference/memory.md#标签与分配归属)
- **验证存档**时，用本版支持的格式和 Schema 生成样本，再由新构建读取。v0.9.0 历史存档兼容不在本版交付范围。需要验证原生类型恢复、任务排空及模块卸载时，可运行仓内场景宿主。[可运行示例](../../examples/serialization/scene/host.cpp)
