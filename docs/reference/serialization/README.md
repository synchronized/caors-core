<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 序列化入口

[原生计划](plan.md) · [契约与存档版本](schema.md) · [自定义编解码与对象引用](codec.md) · [字段后端与格式](formats.md)

游戏配置和存档通过冻结的 `serialization::plan` 采集、构造、原地恢复或整值替换。已知类型的配置使用 Plan 读写普通 JSON 或 MessagePack。离线工具可单独使用历史 `data_schema`；需要在没有契约时交换任意 `caors::value` 的工具可选择自描述格式。[Plan 接口](../../../include/caors/serialization/plan_set.h) · [配置入口](../../../include/caors/serialization/json.h)

JSON 和 MessagePack 的原生对象便捷入口均须传入冻结 Plan。原生对象与不可变值之间使用 `plan.capture(ref)` 和 `plan.restore_into(ref, value)`。采集接受同代的只读借用，拥有型 Any 可以传 `borrow()`。`json::parse` 和 `messagepack::parse` 可独立解析格式。[JSON 格式入口](../../../include/caors/serialization/json.h)

离线存档工具请求 CMake 组件 `serialization_format`，链接 `caors::serialization_format`，使用 `serialization/json/value.h`、`serialization/messagepack/value.h` 和 [YAML 入口](formats.md#yaml-逻辑值)读写逻辑值。仅做契约校验或字段迁移时，可独立链接 `caors::serialization_schema`。这条路径无需原生类型注册表或 GLM。[离线检查器示例](../../../tests/installed_package/save_inspector/inspect.cpp)

游戏只保存自定义 C++ 类型时，请求 `COMPONENTS serialization_native` 并链接 `caors::serialization_native`，包含 `caors/serialization/native.h`。应用登记自己的类型和存档属性，然后用同一个冻结计划读写 JSON 或 MessagePack。存档中包含 CAORS 数学类型时，改用 [math_serialization 组件](../math.md#冻结计划的具名记录)。[自定义玩家存档](../../../tests/installed_package/components/serialization_native.cpp)

业务 Codec 在注册代中显式登记。存档格式若需要区分 Codec 版本，宿主要根据存档的版本标识选择冻结 Plan。即使两个版本导出相同的字段类型，同一段 JSON 或 MessagePack 也可能被不同的 Codec 解出不同的业务值。[双版本 Codec 用例](../../../tests/serialization/codec/custom_codec_test.cpp)

## 用冻结 Plan 读写普通配置

根登记 `plan_operation::capture | plan_operation::restore_into` 后，保存冻结计划集，从中取出 `plan`，并在执行期间持有计划集。JSON 和 MessagePack 入口可以直接接收原生配置对象：它们使用计划所属注册代和编译好的字段绑定，宿主原生类型须匹配根类型。已有同代 `meta::any_ref` 的动态调用方也可传入借用。

```cpp
auto loaded = caors::serialization::json::restore_into(plan, config, json_text);
if (!loaded) return loaded.error().cause;
auto saved = caors::serialization::json::encode(plan, config);
```

冻结记录的字段选择也覆盖显式登记的基类属性，绑定保存宿主到声明类的地址转换。记录写出稳定字段名，位置序列写成数组，枚举写登记名称。普通标识和类型标识都使用 `guid`，JSON 将 GUID 和身份引用写为字符串。可选字段缺失时原地恢复保留原值，显式 `null` 清空该字段。输入中的未知字段默认报错，可通过 `execution_options::ignore_unknown_fields` 跳过。普通 JSON writer 以可往返的十进制文本写出有限浮点数。64 位整数使用整数读写。`execution_options::max_bytes` 限制整份普通配置输入或输出的字节数，默认 64 MiB。

记录、标量、枚举、GUID、可选值和位置序列可直接写到格式后端。遇到关联容器、身份序列、带标记的分支、独占对象或自定义 Codec 时，普通配置入口按该根冻结的契约编解码逻辑值。读取先完成解析和预检，再原地恢复。解析或预检失败保留宿主原值；原生 setter 失败可能保留之前成功的写入。[配置往返](../../../tests/serialization/value/plan_io_test.cpp) · [独占对象往返](../../../tests/serialization/value/owned_object_test.cpp)

同一计划用 `messagepack::encode(plan, host.as_const())` 写出字节，用 `messagepack::restore_into(plan, host, bytes.view())` 读回。需要接收完整逻辑事件时可调用 `plan.write(logical_writer, host.as_const())`；`value_writer` 的 `finish()` 在收到一个完整根后交付值。外部 writer 在失败前可能已经收到部分事件。

公共 reader、writer 和 Codec 回调可返回带有自定义标准分类的 `caors::error`。

冻结 Plan 的 `writer` 以逻辑事件描述标量、字段、序列身份和标签等内容。普通配置可以直接写进调用方的缓冲区。需要保留完整逻辑值时使用 `value_writer`。

`json::open_reader(plan, text)` 和 `messagepack::open_reader(plan, bytes)` 返回拥有解析结果的 Reader。输入缓冲可以释放，`root()`、`find(name)` 和 `at(index)` 取得的节点则须在 Reader 存活时使用。普通记录和位置序列使用成员索引，带标签或身份等形状由冻结契约解码成不可变值。`value_reader` 可借用已有的 `caors::value`，各后端都支持重复、乱序读取。

## 命名空间

序列化模块的推荐类型名位于 `caors::serialization` 命名空间，例如
`serialization::record`、`serialization::field`、
`serialization::writer`、`serialization::reader`、
`serialization::json::writer`、`serialization::messagepack::writer`、`serialization::value_reader` 和
`serialization::cap::codec`。
普通 JSON 与 MessagePack 的操作分别位于 `serialization::json` 与 `serialization::messagepack`。

## 文件组织

序列化模块按职责拆分公共头文件：

- `caors/serialization/detail/field_reader.h` 和 `caors/serialization/detail/field_writer.h` 定义[字段后端接口](formats.md#字段后端)。
- `caors/serialization/metadata.h` 提供注册时填写的 `record`、`field`、`variant_schema`、`use_capability<C>` 和构造绑定。只登记这些注解的代码可以单独包含此头。
- `caors/serialization/plan_set.h` 提供 `plan_set_builder`、`plan_set_ref` 与根 `plan`。它继续包含上述注册注解。
- `caors/serialization/types.h` 提供共用的执行选项、计划错误和逻辑值解析结果类型。
- `caors/serialization/writer.h` 提供事件接口 `writer` 和收集单个不可变值的 `value_writer`。普通 JSON 写出后端见 `caors/serialization/json/writer.h`。
- `caors/serialization/reader.h` 提供逻辑读取接口 `reader`、借用的 `reader_node` 和从不可变值读取的 `value_reader`。
- `caors/serialization/cap/codec.h`：注册代 Codec 的契约、绑定与视图。
- 使用字段级后端 `json::field_reader` 的代码须显式包含 `caors/serialization/json/field_reader.h`。普通配置通过 `json::open_reader(plan, text)` 取得逻辑 Reader。
- `caors/serialization/json.h` 声明 `json::parse`，`caors/serialization/messagepack.h` 声明 `messagepack::parse`。两者均可将普通格式输入解析为不可变值。
- 仅处理普通输入、离线契约或自描述 Value 的工具可直接包含 `caors/serialization/json/value.h`、`caors/serialization/messagepack/value.h`。两个格式总入口同时提供原生 Plan 重载。
- `caors/serialization/data_schema.h` 定义离线数据契约，`caors/serialization/record_migration.h` 定义记录版本和持久化路径的迁移。
- `caors/serialization.h`：序列化模块聚合入口，包含序列化入口和 STL 容器 traits 适配。
- `caors/traits/*.h`：类型名和容器类扩展点主模板。
- `caors/meta/cap/intrinsic_traits.h`：STL/CAORS 容器和反射 traits 的适配聚合入口。

`src/caors/serialization/` 下，`plan/` 负责计划编译、采集、恢复及按计划建立读取索引，`io/` 放格式间共用的读写实现。`json/` 和 `messagepack/` 各自维护本格式的 Plan 入口、解析、写出及 Value 编解码，`schema/` 维护离线契约、契约文档和记录迁移。

## API 命名规则

格式命名空间为 `caors::serialization::json` 和 `caors::serialization::messagepack`。两种后端采用相同的操作名。

| 调用 | 写出的格式或读取效果 |
| --- | --- |
| `encode(value)` / `decode(input)` | 完整往返 [caors.value 自描述文档](schema.md)。读取时严格校验信封。 |
| `parse(input)` | 从普通 JSON 或 MessagePack 输入推导逻辑值。 |
| `encode(schema, value)` / `decode(schema, input)` | 使用显式离线契约读写普通格式。 |
| `encode(plan, object)` / `restore_into(plan, target, input)` | 保存原生对象，或原地恢复已有对象。 |
| `open_reader(plan, input)` | 返回拥有解析结果的逻辑 Reader，可多次访问根及其子节点。 |
| `messagepack::encode_plain(value)` | 将逻辑值直接编码为标准 MessagePack 字节。 |

原生对象读写复用已冻结的根计划。编译时选择类型与契约，执行时用 `execution_options` 指定资源和预算。

## API 速查

| API / 配置 | 用途 | 备注 |
| --- | --- | --- |
| `plan.capture(root)` | 采集不可变值 | 接受同代的可写或只读根借用 |
| `json::encode(schema, value)` | 按契约将不可变值写为普通 JSON | 返回拥有型文本 |
| `json::encode(plan, object)` | 输出普通配置 JSON | 按根的冻结契约编码 |
| `plan.write(writer, root)` | 直接写到格式后端 | 支持直接写出的根可复用 JSON writer 的输出缓冲区 |
| `serialization::json::parse()` | 将 JSON 文本解析为不可变值 | 支持 parser 侧 `json::options` |
| `plan.restore_into(root, value)` | 从不可变值读回对象 | 按冻结契约预检并写回可写根 |
| `json::restore_into(plan, object, text)` | 从普通配置 JSON 读回对象 | 按冻结契约解析、预检并恢复 |
| `serialization::execution_options` | Plan 单次执行的资源与预算 | 设置结果资源、暂存资源、逻辑深度和大小上限 |
| `json::options` | JSON 格式选项 | 由具体 reader、writer 或解析入口接收 |

自定义逻辑后端使用 `plan.write(writer, root)` 写出，使用 `plan.restore_into(root, reader.root())` 读取。原生记录通过 `constructor_binding` 或 `factory_binding` 声明构造参数，自定义 Codec 可实现 `construct(reader_node, memory_resource*)`。根的深度为 1，单次操作用 `execution_options::max_depth` 限制逻辑树深度。

## 验证入口

记录绑定、原生构造、逻辑读写、契约导出与迁移的用例位于 [Serialization 测试](../../../tests/serialization)。

## 相关入口

- 公共聚合头：`include/caors/serialization.h`。
- 按职责拆分的公共头位于 `include/caors/serialization/`。
- 行为测试：`tests/serialization/`。
