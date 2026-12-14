<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Serialization

游戏配置和存档通过冻结的 `serialization::plan` 采集、构造、原地恢复或整值替换。已知类型的配置使用 Plan 读写普通 JSON 或 MessagePack。离线工具可单独使用历史 `data_schema`；需要在没有契约时交换任意 `caors::value` 的工具可选择自描述格式。[Plan 接口](../../include/caors/serialization/plan_set.h) · [配置入口](../../include/caors/serialization/json.h)

JSON 和 MessagePack 的原生对象便捷入口均须传入冻结 Plan。原生对象与不可变值之间使用 `plan.capture(ref)` 和 `plan.restore_into(ref, value)`。采集接受同代的只读借用，拥有型 Any 可以传 `borrow()`。`json::parse` 和 `messagepack::parse` 可独立解析格式。[JSON 格式入口](../../include/caors/serialization/json.h)

离线存档工具请求 CMake 组件 `serialization_format`，链接 `caors::serialization_format`，使用 `serialization/json/value.h` 与 `serialization/messagepack/value.h` 读写逻辑值。仅做契约校验或字段迁移时，可独立链接 `caors::serialization_schema`。这条路径无需原生类型注册表或 GLM。[离线检查器示例](../../tests/installed_package/save_inspector/inspect.cpp)

游戏只保存自定义 C++ 类型时，请求 `COMPONENTS serialization_native` 并链接 `caors::serialization_native`，包含 `caors/serialization/native.h`。应用登记自己的类型和存档属性，然后用同一个冻结计划读写 JSON 或 MessagePack。存档中包含 CAORS 数学类型时，改用 [math_serialization 组件](math.md#冻结计划的具名记录)。[自定义玩家存档](../../tests/installed_package/components/serialization_native.cpp)

业务 Codec 在注册代中显式登记。存档格式若需要区分 Codec 版本，宿主要根据存档的版本标识选择冻结 Plan。即使两个版本导出相同的字段类型，同一段 JSON 或 MessagePack 也可能被不同的 Codec 解出不同的业务值。[双版本 Codec 用例](../../tests/serialization/codec/custom_codec_test.cpp)

## 用冻结 Plan 读写普通配置

根登记 `plan_operation::capture | plan_operation::restore_into` 后，保存冻结计划集，从中取出 `plan`，并在执行期间持有计划集。JSON 和 MessagePack 入口可以直接接收原生配置对象：它们使用计划所属注册代和编译好的字段绑定，宿主原生类型须匹配根类型。已有同代 `meta::any_ref` 的动态调用方也可传入借用。

```cpp
auto loaded = caors::serialization::json::restore_into(plan, config, json_text);
if (!loaded) return loaded.error().cause;
auto saved = caors::serialization::json::encode(plan, config);
```

冻结记录的字段选择也覆盖显式登记的基类属性，绑定保存宿主到声明类的地址转换。记录写出稳定字段名，位置序列写成数组，枚举写登记名称。普通标识和类型标识都使用 `guid`，JSON 将 GUID 和身份引用写为字符串。可选字段缺失时原地恢复保留原值，显式 `null` 清空该字段。输入中的未知字段默认报错，可通过 `execution_options::ignore_unknown_fields` 跳过。普通 JSON writer 以可往返的十进制文本写出有限浮点数。64 位整数使用整数读写。`execution_options::max_bytes` 限制整份普通配置输入或输出的字节数，默认 64 MiB。

记录、标量、枚举、GUID、可选值和位置序列可直接写到格式后端。遇到关联容器、身份序列、带标记的分支、独占对象或自定义 Codec 时，普通配置入口按该根冻结的契约编解码逻辑值。读取先完成解析和预检，再原地恢复。解析或预检失败保留宿主原值；原生 setter 失败可能保留之前成功的写入。[配置往返](../../tests/serialization/value/plan_io_test.cpp) · [独占对象往返](../../tests/serialization/value/owned_object_test.cpp)

同一计划用 `messagepack::encode(plan, host.as_const())` 写出字节，用 `messagepack::restore_into(plan, host, bytes.view())` 读回。需要接收完整逻辑事件时可调用 `plan.write(logical_writer, host.as_const())`；`value_writer` 的 `finish()` 在收到一个完整根后交付值。外部 writer 在失败前可能已经收到部分事件。

公共 reader、writer 和 Codec 回调可返回带有自定义标准分类的 `caors::error`。

冻结 Plan 的 `writer` 以逻辑事件描述标量、字段、序列身份和标签等内容。普通配置可以直接写进调用方的缓冲区。需要保留完整逻辑值时使用 `value_writer`。

`json::open_reader(plan, text)` 和 `messagepack::open_reader(plan, bytes)` 返回拥有解析结果的 Reader。输入缓冲可以释放，`root()`、`find(name)` 和 `at(index)` 取得的节点则须在 Reader 存活时使用。普通记录和位置序列使用成员索引，带标签或身份等形状由冻结契约解码成不可变值。`value_reader` 可借用已有的 `caors::value`，各后端都支持重复、乱序读取。

## 离线契约与格式往返

需要跨版本加载的资产从第一版起登记稳定的记录 GUID 和非零版本，并保存该版本的契约快照。宿主应能从资产或随附清单确定源快照。加载时用源快照解码，按相邻版本的 `record_revision` 改名或插入新增字段的值，再交给目标 Plan 恢复。持久化的属性路径用同一迁移规则映射。[两版 Plan 生成的存档用例](../../tests/serialization/value/record_migration_test.cpp)

用 `plan.export_schema()` 取得所选策略的独立快照。快照持有名称和节点，可描述递归记录、枚举别名、定长及身份序列、带类型约束的映射键、可空值和封闭分支。用 `encode_schema` 将快照写成逻辑值，再用任一自描述格式保存；`decode_schema` 检查版本和节点引用后重建快照。节点下标仅在该文档中有效。Codec 可提供静态 `data_schema schema()` 声明载荷。省略时采用 opaque 节点，验证器报告 `contains_opaque`，其内部仅检查通用结构与预算。[契约接口](../../include/caors/serialization/data_schema.h)

| 资产或工具输入 | 写出与读回 |
| --- | --- |
| 按源版本契约写出的普通 JSON 配置 | `json::encode(schema, value)`、`json::decode(schema, text)` |
| 已知契约的 MessagePack 存档 | `messagepack::encode(schema, value)`、`messagepack::decode(schema, bytes)` |
| 无 Schema 的逻辑值或契约快照 | 同名函数省略 schema 参数，读写带版本的自描述文档 |

例如，工具需要保存 80 层的记录树时，可调用 `json::encode(root, {.max_depth = 80})`，读回时也要传入相同或更大的预算。MessagePack 使用同一选项。内存中的 `caors::value` 可独立组装，深度预算在每次格式读写时生效。预算范围见[格式参数](../../include/caors/serialization/value_format.h)。

普通 JSON 的字符串键映射写作对象，其他键写作键值对数组。身份元素写作 `{"$id":uuid,"$value":payload}`，全局分支用 `$type`，域内分支用 `$case`。二进制使用 Base64。普通配置只接受有限浮点；64 位整数由 CAORS 精确读写，跨仅支持双精度数值的工具时可选自描述格式。自描述 JSON 的整数载荷为十进制字符串。[历史配置用例](../../tests/serialization/value/data_schema_test.cpp)

自描述 MessagePack v1 的根为三项数组 `["caors.value", 1, node]`。GUID 使用类型号 1 的 fixext16，后随 16 个 GUID 字节。非负有符号整数写入 int64；无符号整数用无符号表示，浮点保留 f32/f64，二进制使用 bin。映射使用原生 map。复合节点的数组形式如下，空序列也带模式。[字节样本与往返用例](../../tests/serialization/messagepack/value_messagepack_test.cpp)

| 节点 | MessagePack v1 数组 |
| --- | --- |
| 记录 | `[0, record_guid, fields]`，匿名记录使用 nil GUID |
| 位置序列 | `[1, elements]` |
| 身份序列 | `[2, [[element_guid, value], …]]` |
| 全局分支 | `[3, tag_guid, value]` |
| 域内分支 | `[4, domain_guid, case_id, value]` |

## 迁移存档字段和持久化路径

以完整历史快照和相邻修订调用 `record_migration::build(snapshots, revisions)`。每一步显式指定中间快照，由局部记录 GUID 和版本定位修改；外层记录可以沿用原版本。迁移校验源值和每一步的结果，编译后的链与注册表寿命独立。使用自定义回调时须保持其实现可用。[迁移接口](../../include/caors/serialization/record_migration.h)

例如，玩家统计从 v1 升至 v2，`legacy_score` 改名为 `score`，并删除 `removed`。下面的 `historical_value` 是从存档读出的不可变 `caors::value`，`override_path` 是宿主持久化的字段路径。

```cpp
namespace ser = caors::serialization;
ser::record_revision revision{stats_guid, 1, 2, {{"legacy_score", "score"}}, {"removed"}};
auto current = plan.export_schema();
if (!current) return current.error().cause;
// historical_schema 是从存档契约文档恢复的 data_schema。
auto step = ser::record_migration::build(std::array{historical_schema, *current},
                                         std::span{&revision, 1});
if (!step) return step.error().cause;
auto upgraded = step->migrate(historical_value);
if (!upgraded) return upgraded.error().cause;
auto mapped = step->migrate_path(override_path);
```

| 旧路径 | 映射结果 |
| --- | --- |
| `player.legacy_score` | `remapped`，新路径为 `player.score` |
| `players[2].legacy_score` | `remapped`，新路径为 `players[2].score` |
| 根记录上的 `legacy_score` | `unchanged`，规则只作用于玩家统计的 GUID |
| `player.removed` | `removed` |
| 源契约里没有的字段 | `unresolved` |

数据和路径共用同一份规则。即使本次存档缺少非必需字段，也可以按契约迁移指向它的路径。迁移检查源字段的种类、所属记录 GUID、必需字段和遍历预算，也检查将被删除的内容。目标可以新增非必需字段，缺失值由宿主或当前 Plan 按恢复语义处理。迁移失败保留原值，成功结果可交给当前 Plan 的 `restore_into` 或 `construct`。[存档与 Plan 恢复用例](../../tests/serialization/value/record_migration_test.cpp)

路径可穿过固定或动态位置序列、身份序列、键值映射与带标记的分支。身份和键保留在路径中，元素是否存在由具体存档决定。声明式修订可改名、删除或给新字段插入默认值；自定义转换接管完整记录，内部路径由 `transform_path` 显式映射，缺少映射时返回 `unresolved`。[跨两次升级的路径用例](../../tests/serialization/value/data_schema_test.cpp)

## Plan 如何选择持久化策略

在类型注册上调用 `.metadata(serialization::use_capability<C>{})`，可以为同时支持多种协议的类型固定存档形状。例如用 `C = meta::cap::sequence` 按顺序保存，用 `C = meta::cap::associative` 按键值关系保存。选中序列时，已有的 `sequence_identity` 继续提供元素身份。显式 Record 或带 `variant_schema` 的 Variant 也参与选择。

若未指定，Plan 先使用本注册代为类型登记的 `serialization::cap::codec`，再尝试推导唯一的默认表示。多项选择冲突时，`plan_error::candidates` 列出相关名称，嵌套字段可结合 `path` 定位。构建时会分别检查根请求的操作，缺少任一方向就返回失败。计划诊断的 `phase` 标识出错阶段，`native_type` 标识原生类型，已登记持久身份时同时提供 `type_guid`。构建递归子计划时保留出错子类型，执行边界可用根类型定位对应计划。

## Plan 中的原生表达

原生类型通过 `meta::cap::representation` 声明单步表达类型，并通过 `.metadata(use_capability<meta::cap::representation>{})` 授权该转换用于存档。采集要求正向转换，
构造要求反向转换且表达值可构造；原地恢复还要求目标能够安装完整候选。计划支持多步表达链，
直接复用最终表达类型的逻辑形态及空值规则。转换失败向调用方传递错误。

### 元组的持久化

`meta::cap::tuple` 提供 pair 和 tuple 的反射访问。冻结 Plan 由业务类型登记存档形状。pair 可直接把两个成员登记为具名字段；异质 tuple 可用 `representation` 转换到具名 Record。空 tuple 可登记为空 Record，写成 `{}`。含只读成员的记录可以采集，构建恢复计划时会报告不可写的字段。

需要固定位置的数组时，同质元素可显式转换为 `std::array<T, N>`。长度或元素类型不匹配会使恢复失败。异质数组需要按其业务格式提供 `serialization::cap::codec`。[元组的冻结计划用例](../../tests/serialization/container/tuple_variant_test.cpp)

## 扫描存档中的对象引用

编辑器可以用 `plan.scan_references(value)` 从存档列出依赖，也可以传入 `json::open_reader` 或 `messagepack::open_reader` 返回的 Reader 的 `root()`。扫描借用现有冻结计划，只读逻辑数据，无需创建宿主或加载目标。

例如，一个记录保存自己的 GUID 字段 `id`，还有一组登记了 `meta::cap::identity_reference` 的 `links`。若 `links` 依次为 B、B、nil，扫描返回两条 B，路径分别为 `["links", "0"]` 和 `["links", "1"]`。每条结果包含目标 GUID、引用域、声明的目标类型 ID 和拥有的路径。普通 GUID 和 nil 引用跳过，未加载目标的非空 GUID 仍会报告。[引用图用例](../../tests/serialization/value/reference_graph_test.cpp)

路径中的序列和映射下标对应本次输入的位置，映射条目通过 `key` 或 `value` 区分两侧。可空值和显式表示类型使用内部值的位置。封闭分支使用分支编号，独占多态对象使用 `$value` 进入载荷。读取受执行预算约束，失败时返回 `plan_error`。

自定义 Codec 用静态函数 `references()` 声明哪些存档字段可能含对象引用。例如，物品的 `id` 和 `target` 都编码为 GUID，只有 `target` 引用另一个对象。在物品 Codec 中声明：

~~~cpp
using codec = caors::serialization::cap::codec;
static codec::reference_fields references() {
  return {codec::field<link>("target")};
}
~~~

登记 `codec::of<item, item_codec, link>()` 后，扫描在字段实际出现时交给 `link` 的冻结计划。字段是否必填由 Schema 决定。计划构建会检查子类型是否已声明、字段是否重名，以及显式记录契约中是否存在该字段。[Codec 字段扫描用例](../../tests/serialization/value/reference_graph_test.cpp)

返回空列表 `return {};` 表示整个载荷无对象引用，扫描仍检查输入契约和预算。标准路径、时长和系统时间点 Codec 都使用这项声明。省略 `references()` 的 Codec 在被扫描时返回 `unsupported`，调用方可据此识别依赖清单无法生成的存档。

## Plan 中的自定义 Codec

为类型登记 `serialization::cap::codec::of<T, Codec>()` 生成的能力绑定后，Plan 通过 Codec 的静态函数处理该类型。
三个方向按根请求分别检查。采集调用 `write(writer&, const T&)`，构造调用
`construct(reader_node)`，就地更新调用 `restore_into(reader_node, T&)`。
整值替换先构造候选，成功后才安装。记录字段的 Codec 如果只提供构造入口，Plan 可通过字段的 setter 或可赋值的可写成员安装候选。Codec 也可用于容器元素。

```cpp
struct distance { std::int64_t metres; };
struct distance_codec {
  static constexpr bool nullable = false;
  static caors::error write(caors::serialization::writer& out, const distance& d) {
    return out.write_i64(d.metres);
  }
  static caors::result<distance> construct(caors::serialization::reader_node in) {
    if (const auto* n = in.get_if<std::int64_t>()) return distance{*n};
    return caors::unexpected{caors::error{caors::serialization::errc::invalid_type}};
  }
};
auto status = types.type<distance>(distance_guid)
    .capability(caors::serialization::cap::codec::of<distance, distance_codec>())
    .commit();
```

若自定义记录中有字段需要按另一个原生类型的策略处理，可登记 `codec::of<Parent, ParentCodec, Child>()`。冻结计划只需添加 `Parent` 根。计划在同一注册代解析 `Child`，并按父回调的方向检查子计划的采集或构造能力。

- 写回调可接收第三个参数 `codec_write_context& ctx`。在 `out.begin_record(...)` 与 `out.end_record()` 之间调用 `ctx.write_field("payload", value.payload)`，由子计划写入名称和值。
- 构造回调可使用 `construct(reader_node, memory_resource*, codec_read_context& ctx)`。就地更新可使用 `restore_into(reader_node, Parent&, codec_read_context& ctx)`。两者均可调用 `ctx.construct_field<Child>("payload")`，成功时得到拥有子对象的 `meta::any`。
- 上下文的寿命限于回调，字段执行受深度和节点预算约束。未声明类型返回 `unsupported`。父 Codec 自行定义线上的记录形状，可通过 `schema()` 指定格式解码所需的精确标量类型。采集和恢复预检发现契约错误时，`plan_error::path` 包含父字段和载荷内的具体位置。例如，`payload` 中的序列 `samples` 缺少第三项的必填字段 `value`，路径为 `["payload", "samples", "2", "value"]`。[具名字段组合用例](../../tests/serialization/value/plan_codec_test.cpp)

如果同一字段在不同实例中可以保存不同原生类型，把所有候选列在 `codec::of<Parent, ParentCodec, Children...>()` 中，并为每个候选登记稳定 GUID。例如，秒和毫秒都可能编码为数字 `7`。父 Codec 可以把实际类型的 GUID 写到 `type` 字段，再调用 `ctx.write_dynamic_field("value", payload.borrow())` 写出数值。读取时，父 Codec 从 `type` 取回 GUID，调用 `ctx.construct_dynamic_field("value", guid)` 得到对应类型的 `meta::any`。JSON 和 MessagePack 使用同一套选择规则。空 GUID 返回 `invalid_type`，候选列表以外的 GUID 返回 `unsupported`，错误路径包含载荷字段名。[秒和毫秒往返用例](../../tests/serialization/value/plan_codec_test.cpp)

动态构造只决定读写时执行哪个子计划。引用扫描的 `references()` 仍按字段名指定固定子类型；各候选的引用形状不同时，这个声明无法表达按 GUID 分派的扫描逻辑。

也可以从 `type.capability<serialization::cap::codec>()` 取得相同的类型句柄。
`codec.construct(input, resource)` 在指定资源上构造值，`codec.bind(host)` 的结果可调用
`write(out)`，就地恢复需要显式 `bind<meta::cap::access::read_write>(host)`。
绑定校验宿主的类型和注册代，插件分离后调用返回错误。直接调用使用逻辑 Reader/Writer，执行预算与 Schema 校验由冻结计划负责。

需要为结果对象分配存储时，类型化 Codec 可实现 `construct(reader_node, memory_resource*)`，并将收到的资源交给业务工厂。若同时提供单参数版本，绑定优先使用双参数版本。资源须活过所有从中分配的对象；直接调用时资源指针可以为空。使用单参数 `construct(reader_node)` 的 Codec 可以继续使用原签名。

对 `std::filesystem::path`、标准纳秒至小时的六种整型时长以及 `system_clock::time_point`，
包含 `caors/serialization/cap/codec/std.h` 后可用 `.capability(serialization::cap::codec::of<T>())`
显式登记。普通 JSON 和 MessagePack 中，路径使用 UTF-8 通用路径字符串，时长使用自身单位的有符号整数，
系统时间点使用 Unix epoch 毫秒，亚毫秒向零截断。超出时钟范围的输入会使恢复失败并保留原值。

这个 Codec 支持采集、构造和整值替换。额外请求就地恢复会使计划构建失败。为同一类型另外声明 `record` 时，Plan 使用记录字段。
透明 Optional 的内部 Codec 须声明 `nullable = false`，执行时也会拒绝其读写 Null。

写出端接受一个完整逻辑值的事件，记录、序列、映射须给出实际项数。读入端可按字段名或下标
借用子节点，借用仅在回调期间有效。Plan 的 Core Value 适配检查深度、节点、容器项数、
文本和二进制字节限制。自定义读取错误会传给调用方，并保留外层记录字段或容器元素的路径。

### 原生指针字段

`T*`、`std::unique_ptr<T>`、`std::shared_ptr<T>` 可以通过反射检查。冻结 Plan 只处理记录策略选中的属性，默认 `record{}` 只包含显式标记的字段。选中的字段若缺乏持久化策略，构建阶段即返回错误及字段路径。需要保存资源 ID 或对象 ID 时，为业务类型登记身份引用或 Codec。需要按值保存独占多态对象时，登记具体候选并使用 `caors::owned_object<Base>`。若容器中独占指针的业务含义只是一个可空值，可在该注册代为元素类型显式选择 `representation`，并提供双向转换。[可空整数向量用例](../../tests/serialization/container/vector_test.cpp)

### 借用视图快照

冻结 Plan 的内建 Scalar 要求读回字符串的类型拥有文本或自行管理其生命周期，Sequence 要求拥有元素并覆盖整个容器。选中的 `std::string_view` 或 `std::span<T>` 字段即使显式选择 Scalar 或 Sequence，构建仍会返回 `unsupported`。这个检查同样适用于只申请采集的根。

业务需要保存视图当前内容时，可以为类型显式登记仅实现 `write` 的 `serialization::cap::codec`，并为根申请 `plan_operation::capture`。采集后的快照拥有文本或元素，源视图可以随即失效。读档时恢复到拥有数据的字符串或容器，再由宿主建立视图。[文本与序列快照用例](../../tests/serialization/codec/builtin_string_view_test.cpp)

## Plan 中的身份引用

显式适配 `meta::cap::identity_reference` 的宿主以 GUID 持久化。空引用编码为 nil GUID。
引用域和声明目标保留在绑定中，采集和恢复均无须加载目标。构造引用时使用宿主的默认构造和
GUID 写入操作；仅支持读取的绑定可以构建采集计划。

## Plan 中的 Variant

通过 `variant_schema{domain, alternative_ids}` 为每个原生分支提供稳定的 32 位 ID。
表按原生下标排列，域 GUID 必须非空，ID 必须唯一，零是有效 ID。构建计划会检查分支数量和各子计划。
采集产生 scoped Tagged，恢复时同时匹配域与 ID。valueless、未知 ID、错误的域和裸 Null 均被拒绝。
调整原生候选顺序时，应将原有稳定 ID 随对应分支一起调整。

## Plan 中的可空值

`meta::cap::optional` 在计划中透明编码。空值写为 Null，有值时直接写内部值。
只有内部策略确定无法产生 Null 时才能构建该计划；嵌套的透明 Optional 无法区分两层空值。
恢复 Null 会清空目标。恢复非空输入时先构造内部候选，再重建目标元素。

## 从原生记录采集不可变值

`meta::registry_builder` 构建一代独立的反射描述。直接在原生类型和属性上附加 Serialization 定义的 `record`、`field`。默认只采集标记的属性，`record_policy::all` 可显式选择本地实例属性。`field` 的 `name` 决定存储名称，业务字段可使用 `$type` 等名称。pair 或 tuple 也可登记 GUID、`record` 和命名属性，冻结计划按这些属性采集和恢复。例如可将 `std::pair` 的 `first`、`second` 成员分别登记为 `left`、`right`。数学类型的具名记录和矩阵列序见[数学类型序列化](math.md#冻结计划的具名记录)。

冻结计划按申请的操作校验标量绑定。采集需要读取操作，就地恢复需要对应的写入操作；同一标量可以只启用其中一个方向。

```cpp
struct player { int score; int temporary; };
constexpr auto player_id = caors::guid::literal("a52f08d7-5c5f-4dcc-9e71-776acf39c757");
caors::meta::registry_builder types;
auto status = types.type<player>(player_id)
    .metadata(caors::serialization::record{})
    .property<&player::score>("score")(caors::serialization::field{})
    .property<&player::temporary>("temporary")
    .commit();
```

注册成功后，冻结类型并选择根需要的操作。每个 `result` 都应先检查；下面用 `.value()` 简写成功路径。

```cpp
using namespace caors::serialization;
auto registry = types.build().value();
auto type = registry.resolve<player>();
plan_set_builder builder{registry};
auto registration = builder.add_root(type, plan_operation::capture |
                                           plan_operation::construct |
                                           plan_operation::restore_into);
// 检查 registration 后再构建。
auto plans = builder.build().value();
auto root = plans.find(type).value();
player source{12, 5};
auto ref = caors::meta::make_any_ref(type, source);
auto saved = root.capture(ref).value();
auto candidate = root.construct(saved).value();
auto restored = root.restore_into(ref, saved);
```

计划集拥有冻结注册代，`find()` 返回的根计划借用计划集。构建时逐项检查申请的操作；仅登记采集时允许只读 getter。数据成员在采集时只读借用，按值返回的 getter 只求值一次。`construct()` 值初始化同类型对象，成功时交付拥有对象的 `meta::any`。对象反射查询期间须保持注册代有效。`restore_into()` 需要同代、同类型的可写目标并保持根对象地址。

记录字段使用 `field{.required = true}` 声明必须出现。可选字段缺失时保留目标现值或新对象的初值。写入前会预检整棵记录的 GUID、字段与标量，包括同符号整数的原生范围和浮点宽度。未知字段默认报错，`execution_options::ignore_unknown_fields` 可显式忽略。`string_name` 默认只恢复已经驻留的名称，显式设置 `allow_intern` 方可新增名称。实际写入时消耗 Runtime 共享额度，耗尽时通过 `plan_error::cause` 返回 `no_buffer_space`。

`.property<&T::get, &T::set>("name")(field{})` 可登记 getter 和 setter。部分嵌套记录通过 setter 写回时，先读取已有子对象的副本，更新输入里出现的字段，再调用一次 setter。结构预检失败发生在原生写入之前。业务 setter 拒绝或抛异常时，构造候选由 RAII 销毁；就地恢复可能已写入先前字段。没有默认构造函数的现有对象仍可登记就地恢复。

需要用完整输入替换原值时，在根上登记 `plan_operation::replace`，然后调用
`root.replace(meta::value_ref::direct(ref), input)`。若目标是属性，可用
`property.bind(host)` 定位。执行先检查目标注册代、原生类型和写入权限，
再构造独立候选。缺失的可选字段沿用候选的构造初值。构造失败会返回原始错误，目标保持原值。
安装调用一次原生赋值或登记的 setter，目标属性的 getter 不参与此步骤。原生写入失败时，
目标状态遵循该赋值或 setter 的保证。

例如加载整个玩家存档时，可以先用冻结的 Schema 解码 JSON 或 MessagePack，再把逻辑值交给
`plan.replace`。即使等级有效、分数在业务校验时被拒绝，当前玩家仍保留读档前的等级和分数。
该用例通过不会抛出的原生赋值安装完整玩家。若改用 `restore_into` 做局部更新，后续字段被拒绝时，
先前写入的等级可能已经生效。[玩家读档用例](../../tests/installed_package/components/serialization_native.cpp)

`std::vector<T, Alloc>`（可直接借用元素）和 `std::array<T, N>` 现在可作为位置序列根或记录字段。
元素类型须具有所申请的采集或构造资格。恢复时先检查序列模式、定长约束、全部元素与预算，
再独立构造每个元素。向量在目标分配器上准备完整结果并安装，数组逐元素赋值。
数组的原生赋值若抛异常，先前写入的元素可能已改变。属性 setter 接收完整集合，旧集合的 getter 不参与写回。
错误路径的序列下标从零开始。借用的 span 和使用代理的 `vector<bool>` 尚无这一默认策略。

有序和无序的唯一键映射（`map`、`unordered_map`）编码为 Core Map；对应的 `set` 和
`unordered_set` 编码为值全为 Null 的 Core Map。键的逻辑表示限于有符号整数、
无符号整数、拥有的文本及 GUID。逻辑键严格区分种类，结果按 Core 键序排列。

`restore_into` 完整替换内容，保留现有容器的分配器、比较器或哈希与相等策略。
若两个输入键转换后在目标上等价，恢复在调用本容器的映射值工厂前失败。键或值的错误路径
以条目下标及 `key` 或 `value` 标示。没有默认构造函数的比较器可用于现有容器的采集和恢复；
独立构造还要求容器本身具有构造资格。能够无异常交换策略的容器在全部候选就绪后交换结果；
其他容器逐节点安装，安装期间原生比较器抛异常可能留下部分内容。
显式改写元素映射的绑定可通过自己的 `visit` 采集。冻结计划只为与原生绑定一致的 Map 和 Set 启用批量恢复，以便在构造映射值之前按目标的等价规则检查全部键。

没有默认构造函数或带只读字段的记录可显式选择构造函数。以下注册把存档字段 `id` 传给构造函数。构建计划时就会校验字段名和原生参数类型。

```cpp
struct ticket {
  explicit ticket(int input) : id(input) {}
  const int id;
};
auto status = types.type<ticket>(ticket_id)
    .metadata(caors::serialization::record{caors::serialization::record_policy::all})
    .property<&ticket::id>("id")
    .constructor<int>()(caors::serialization::constructor_binding{"id"})
    .commit();
```

绑定使用直接字段的逻辑名，列表按签名参数顺序排列。每个绑定字段在构造时必须出现，不能重复，且原生类型必须精确匹配。参数支持按值、`const T&` 和 `T&&` 传递。构造函数和工厂均不得保存对临时参数的引用。未绑定的字段在构造之后恢复，缺失的可选字段保留构造初值。记录含只读字段时可单独申请 `construct`。

使用工厂时改为 `.factory<&make_ticket>()(caors::serialization::factory_binding{"id"})`。同一类型可以登记多个构造签名和工厂。计划只选择带有对应绑定的签名，多个签名带绑定或绑定种类与来源不符都会使计划构建失败。返回 `T` 的工厂可在最终地址生成不可移动对象；返回 `result<T,E>` 时，成功值须可移动或复制到目标，`E` 须可转换为 `caors::error`。工厂失败保留错误分类及所在字段路径，原生异常传播。参数句柄容器使用暂存资源，可转入最终对象的参数值使用结果资源。


这条入口目前支持标量、GUID 和嵌套记录。`json::encode()` 可将 Core 的十三类值写成 `caors.value` v1 文档，`json::decode()` 可独立读回。格式保留整数符号、浮点宽度、记录 GUID、序列身份和分支标签；整数载荷为十进制字符串，二进制载荷为 Base64。读取失败时可查询 `error().offset` 获取原文的字节位置。`value_format_limits` 控制文档字节、节点、逻辑深度、容器项数、字符串与二进制长度，`execution_options` 独立控制原生操作的预算、暂存资源与新对象资源。采用该格式的读写双方需同时切换入口。普通业务 JSON 通过对应契约的 `json::restore_into(plan, object, text)` 读取。

## 设计目标

原生对象的持久化策略、字段集合和操作方向在注册代冻结时确定。一次执行只传入对应的 Plan、对象和执行选项。工具可独立保存逻辑值与契约，按版本规则迁移。兼容字段 Reader 和 Writer 仍可独立调用。

## 核心概念

### 命名空间

序列化模块的推荐类型名位于 `caors::serialization` 命名空间，例如
`serialization::record`、`serialization::field_options`、`serialization::field_schema`、
`serialization::writer`、`serialization::reader`、
`serialization::json::writer`、`serialization::messagepack::writer`、`serialization::value_reader` 和
`serialization::cap::codec`。
普通 JSON 与 MessagePack 的操作分别位于 `serialization::json` 与 `serialization::messagepack`。

### 文件组织

序列化模块按职责拆分公共头文件：

- `caors/serialization/field_schema.h` 提供后端能力标记和单个字段描述。兼容字段后端写出对象从 `field_writer::begin_object()` 开始，实际字段由 `begin_field(field)` 逐个给出。读入对象可传预计字段数给 `field_reader::begin_object(count)`，用于预留暂存空间，实际成员数由输入决定。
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

### API 命名规则

格式命名空间为 `caors::serialization::json` 和 `caors::serialization::messagepack`。两种后端采用相同的操作名。

| 调用 | 写出的格式或读取效果 |
| --- | --- |
| `encode(value)` / `decode(input)` | 完整往返 caors.value v1 自描述文档。读取时严格校验信封。 |
| `parse(input)` | 从普通 JSON 或 MessagePack 输入推导逻辑值。 |
| `encode(schema, value)` / `decode(schema, input)` | 使用显式离线契约读写普通格式。 |
| `encode(plan, object)` / `restore_into(plan, target, input)` | 保存原生对象，或原地恢复已有对象。 |
| `open_reader(plan, input)` | 返回拥有解析结果的逻辑 Reader，可多次访问根及其子节点。 |
| `messagepack::encode_plain(value)` | 将逻辑值直接编码为标准 MessagePack 字节。 |

原生对象读写复用已冻结的根计划。编译时选择类型与契约，执行时用 `execution_options` 指定资源和预算。

### API 速查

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

### 查询原生记录和字段配置

用类型的 `metadata().find<serialization::record>()` 查询记录策略，用属性的 `metadata().find<serialization::field>()` 查询显式字段名、包含策略和必需标记。借用元数据的生命周期由所属注册代决定，使用借用结果时须持有对应代的所有者。

```cpp
auto record = type.metadata().find<caors::serialization::record>();
auto property = type.find_property("health");
auto field = property.metadata().find<caors::serialization::field>();
```

注册时用 `serialization::field{.name = "hp"}` 标注对应属性。记录策略保存在类型上，字段选项保存在属性上。

### 兼容字段后端的选项

`field_schema` 继承 `field_options`，保存 `field_name`、`serialized_name`、`field_id`、版本区间和标志。独立后端通过 `features()` 声明支持的命名字段、数字字段、顺序字段及自描述格式。命名字段优先使用 `serialized_name`，留空时使用 `field_name`。数字字段以非零编号标识。冻结记录使用 `serialization::field` 定义逻辑字段名和必填约束，版本变化使用[相邻版本修订](#迁移存档字段和持久化路径)。

### 兼容字段写出后端

`field_writer` 接收 `begin_object()` 和 `begin_field(field_schema)` 等事件。自定义数字编号后端可以直接读取字段描述中的编号。冻结 Plan 的普通记录按逻辑字段名保存。

### 定位恢复错误

格式后端能定位输入错误时，原生恢复返回的 `plan_error.offset` 是从零起算的字节位置。JSON 和 MessagePack 按 Codec 契约读取时，`path` 同时给出已定位的字段和元素。例如第二项的 `count` 类型错误，会返回 `["samples", "1", "count"]` 和该值的起始偏移。缺少必填字段时，路径包含缺失字段名，偏移指向所属记录的开头。遇到 JSON 语法截断时，路径可定位到已识别的记录字段或位置序列元素；复杂格式包装尚未解析时，路径停在外层。直接从逻辑值恢复时，诊断使用 `path`，`offset` 为空。[格式入口诊断用例](../../tests/serialization/value/plan_codec_test.cpp)

### 恢复多态对象

普通 Record 授权在类型注解登记时绑定到目标原生类型。裸指针、标准智能指针、`reference_wrapper`、`span` 和 `string_view` 不能仅凭 Record 注解持久化。需要保存领域含义时显式选择 Representation、Codec 或引用身份策略。Optional 的空值语义由其能力决定。

对已注册的独占多态对象调用 `json::restore_into(plan, owner, text)`。冻结计划根据类型 GUID 选择当前注册代允许的派生类型，验证并构造载荷后替换目标。[多态封装用例](../../tests/serialization/polymorphic/value_wrapper_test.cpp)

### 引用位置与迁移

`scan_references` 分别报告每处非空引用，允许重复和未加载目标，不递归加载目标。
没有声明扫描契约的 Codec 返回 unsupported。可用 Record 或委托字段分别承载
`instance_path` 和 `object_id`。对同一输入调用 `reference_occurrence::locate`，
从字段、下标和分支恢复拥有型逻辑位置，核对最终 GUID。身份序列保存元素身份，
映射保存严格键。若 `map_key` 为真，引用是末步的键本身，普通 `read_path` 则读取映射值。
原始扫描文本不能单独作为另一个快照的持久地址。见[引用图测试](../../tests/serialization/value/reference_graph_test.cpp)。

`record_migration::build` 按显式给出的相邻快照编译线性链。
声明式改名、删除和常量插入针对旧字段同时解释，拆分和类型转换可用整记录回调。
源数据先校验，每步在候选值上执行并校验目标，失败不修改输入。
源契约之外的字段会被拒绝。需要保留的扩展数据须在契约中声明并由转换显式带入。
跳过未知字段无法恢复原文。缺步拒绝，不搜索替代路线。

路径结果分别为 unchanged、remapped、removed 和 unresolved。
自定义转换缺少路径映射，或把非空尾部错误地映射成空路径时，返回 unresolved。
含插件回调时，可向 build 的第三参数传入宿主持有的模块所有者，最后一份链先析构回调、
再释放所有者。调用方自己的修订副本也必须在卸载前销毁。两参数入口由调用方保证代码寿命。
见[相邻迁移测试](../../tests/serialization/value/record_migration_test.cpp)。

### 格式用途和预算

Authoring 可用具名字段的普通 JSON，Runtime 可按冻结契约读取普通 MessagePack。
Wire 需要双方约定契约或使用自描述信封。直接 Reader、Writer 或领域 Codec 可独立使用，
无需先构造整棵 Value。普通传输字节不保证适合作为 Canonical 输入。

自描述 JSON 和 MessagePack 的 `value_format_limits` 限制单次输入或输出字节、
逻辑节点、深度、单个集合项数、单个字符串和二进制长度。根深度为 1，深度选项最大 256。
普通契约读取跳过未知字段时仍检查物理结构。直接接口各有选项，例如 JSON 的解析深度，
MessagePack 的解析深度、字符串和集合大小，不能假设所有入口共享上述限额。

编码器可能在写出部分内容后才拒绝超限，JSON 解析还有分词和临时存储成本。
这些限制无法约束累计分配、峰值内存或 CPU 时间。处理不可信数据时，宿主仍须限制输入、
资源与执行时间。验证见[读写预算测试](../../tests/serialization/value/format_limits_test.cpp)。

### 规范编码 v1

`caors/serialization/canonical.h` 中的 `serialization::canonical_v1::encode` 复用
`caors.value` 自描述 MessagePack v1。浮点零取正零，NaN 按宽度取大端
`7fc00000` 或 `7ff8000000000000`，保留无穷的符号。整数符号、浮点宽度、
严格键种类、序列模式与元素身份、Tag 域及分支均参与编码。沿用 Value 的字段字节序和
严格键排序，合法 UTF-8 不做 Unicode 归一化。普通 MessagePack 写出仍保留浮点位。

`canonical_v1::fingerprint` 从契约根按广度优先首次发现顺序编号，仅含可达节点。
字段按名称、映射按键再值、分支按全局 GUID 或域和局部编号访问，保留共享与递归边。
枚举名称及别名使用冻结契约的排序。对 ASCII 字节 `caors.schema.fingerprint.v1`
（无尾零）和重编号后 `encode_schema` 文档的规范字节依次计算 SHA-256。
文档 v1 自身可保留任意节点编号，不能直接当作摘要。

摘要覆盖快照内的类型、版本、必需性、长度、身份和可空性等约束。
快照未表达的领域默认值、引用解析规则和 opaque 回调行为由宿主另行版本化；
不能单靠摘要判定这些行为兼容。Native 地址、ABI 与 UI 元数据不参与计算。
`check_fingerprint` 在版本相同而摘要不同时也返回 `schema_mismatch`。
摘要计算会构造规范图和文档，编码阶段沿用默认格式预算。
见[跨平台固定向量](../../tests/serialization/value/canonical_test.cpp)。

### JSON

JSON 字符串和字段名必须是有效 UTF-8。直接读取和 DOM 解析都检查原始字节与转义字符。
向 `json::writer` 写入非法字符串或字段名会返回错误，调用者可以在同一位置重试。

JSON 写出入口：

```cpp
auto text = caors::serialization::json::encode(plan, instance);
```

用 `json::parse()` 取得不可变值。

```cpp
auto value = caors::serialization::json::parse(R"({"score":42})");
if (value) {
  const auto* score = value->find_field("score");
}
```

按冻结计划将完整 JSON 恢复到原生对象：

```cpp
auto status = caors::serialization::json::restore_into(plan, instance, text);
```

文件与网络读取由宿主完成，解析入口只接收完整内存文本。

当前 JSON parser 支持对象、数组、字符串、整数、浮点、`true`、`false` 和 `null`。字符串支持常见转义、
完整 `\uXXXX` UTF-8 解码和 surrogate pair。字段 id 无法从 JSON 对象名表达，因此 JSON 读入主要按字段名匹配。

`json::options` 同时影响 JSON writer 和 parser：

- `pretty` / `indent`：writer 输出换行和缩进。
- `max_parse_depth`：parser 最大对象 / 数组嵌套深度，`0` 表示不限制。
- `allow_trailing_commas`：是否允许对象和数组末尾多一个逗号。
- `duplicate_key_policy` 默认为 `reject`。直接使用 JSON 后端或普通解析器时，可以显式选择 `use_first` 或 `use_last`；冻结 Plan 的记录读取拒绝重复字段。

类型化 `json::field_reader` 扫描对象时，解码后的字段名由本次读取的暂存资源持有。比较字段名称和检查重复键的过程不会将输入文本写入进程驻留池。`json::parse` 和 `messagepack::parse` 把记录字段名保存为拥有式字符串。

### MessagePack

MessagePack 的 `str` 值与对象字段名必须是有效 UTF-8。写入非法文本会返回错误；
`messagepack::encode_plain` 失败时释放临时缓冲区，结果只保存错误。

MessagePack 后端不依赖第三方库。`messagepack::writer` 实现通用 `serialization::writer`，对象字段按
序列化名称写为 map，数组和字典分别写为 MessagePack array 和 map。原生对象的读写使用同一冻结计划。

```cpp
auto bytes = caors::serialization::messagepack::encode(plan, object);
if (bytes) {
  auto restored = caors::serialization::messagepack::restore_into(plan, decoded, bytes->view());
}
```

`messagepack::options` 配置解析器的格式层限制。当前支持
null、bool、整数、float32/float64、字符串、数组和 map；冻结 Plan 直接写出时保留原生 float32/float64 的宽度。bin、extension 和
timestamp extension 尚未实现，遇到这些标记会返回 `serialization::errc::unsupported`。

MessagePack 接收完整 byte span，编码结果为拥有式内存字节缓冲区；不提供文件或流接口。

`messagepack::options` 的 `max_parse_depth`、`max_string_size` 和 `max_container_size` 会在对应分配前
限制嵌套深度、字符串字节数及单个 array/map 的元素数量，`0` 表示不限制。多字节整数和长度始终按
MessagePack 规定的大端字节序处理。

编码结果使用 `messagepack::encode_plain` 指定的结果资源。解析器只在调用期间借用输入和 scratch 资源，返回的不可变值可在资源释放后继续读取。多余字节、截断和超限在写入原生对象之前报错。冻结计划先完成结构与字段预检，再原地写入；原生 setter 失败可能留下先前成功的写入。

### object pointers

冻结 Plan 通过 `meta::cap::identity_reference` 保存对象引用的稳定 GUID。宿主在自己的对象表中解析身份，多个引用和循环引用都可指向同一身份。需要按值保存派生对象时使用 `caors::owned_object<Base>` 并登记候选类型。[身份引用](#plan-中的身份引用) · [原生指针字段](#原生指针字段)

### serialization codec

拥有型字符串和 `guid` 由冻结 Plan 的标量策略处理。借用的 `std::string_view` 需要显式登记只写 Codec 才能保存快照。

冻结 Plan 的扩展协议是 `serialization::cap::codec`。[自定义 Codec](#plan-中的自定义-codec) 说明登记、契约和三个读写方向。

### 配置的业务约束

`data_schema::validate` 检查逻辑值是否符合字段、类型和容器结构。例如，生命值字段可以要求是整数且必须出现；允许的生命值区间由游戏决定。配置加载后，业务代码可用 `property.metadata().find<T>()` 读取允许值或数值范围并决定是否接受。局部恢复时，输入中缺少的可选字段保留目标对象的原值。新建配置对象的初值由成员初始化或构造函数提供；旧版本数据升级时需要补写的字段由对应版本的迁移规则处理。[属性约束](meta.md#属性约束)

### 容器和分支的存档表示

```cpp
namespace caors::meta::cap {

template <typename T>
struct sequence_traits<my_sequence<T>> {
  using value_type = my_sequence<T>;
  static constexpr bool enabled = true;
  using element_type = T;

  static std::size_t size(const my_sequence<T>& values) noexcept;
  static const element_type* element(const my_sequence<T>& values, std::size_t index) noexcept;
  static element_type* mutable_element(my_sequence<T>& values, std::size_t index) noexcept;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static bool insert(my_sequence<T>& values, std::size_t index, T& candidate);
  static bool erase(my_sequence<T>& values, std::size_t index);
};

}
```

游戏保存或加载原生映射时，通过冻结 Plan 处理；已有 `caors::value` Map 可直接交给 JSON 或 MessagePack 的值编解码接口。
独立 pair 和 tuple 的存档形状见[元组的持久化](#元组的持久化)。

冻结 Plan 的分支存档使用稳定标签。[Variant](#plan-中的-variant) 说明类型登记和分支切换。

### 读取不可变值

`serialization::json::parse` 和 `serialization::messagepack::parse` 返回 `result<caors::value>`。保留根值即可借用字段，复制子值可独立持有其载荷。记录字段按名称规范排序，序列保留输入顺序。下面的代码读取配置里的分数。

```cpp
auto root = caors::serialization::json::parse(R"({"score":80})");
if (root) {
  if (const auto* field = root->find_field("score")) {
    const auto* score = field->content.get_if<std::uint64_t>();
  }
}
```

缺省配置下，解析为不可变记录遇到重复名称会报错。JSON 调用方可显式选择 `use_first` 或 `use_last`。MessagePack 解析为映射时检查键类型和重复键。直接按类型读取普通存档仍可按登记的序列化字段名查找。需要保留类型 GUID、序列身份或分支标记时使用自描述格式。[离线契约与格式往返](#离线契约与格式往返)

### 高级用法：序列化 schema 注册

业务类型在注册时给类型标注记录策略，给参与持久化的属性标注字段策略。

```cpp
caors::error status =
    caors::meta::registration::type_<actor>(registry, "game.actor")
        .property("id", &actor::id, caors::serialization::field{})
        .property("health", &actor::health, caors::serialization::field{})
        .metadata(caors::serialization::record{})
        .commit();

if (status.failed()) {
  // 处理重复注册、缺失类型等错误。
}

caors::meta::type type = registry.find_type<actor>();
const auto* policy = type.metadata().find<caors::serialization::record>();
```

记录策略和字段元数据指针借用所属注册代。重复注册同一个
类型会返回 `meta::registration_errc::duplicate_id`，已有注册数据保持不变。显式字段注解随属性一同登记，查询使用 `property.metadata().find<serialization::field>()`。序列化字段元数据推荐在启动期或
模块加载期完成。进入只读运行期前调用 `registry.freeze()` 校验并冻结注册表，之后新的 schema 注册会返回
`meta::registration_errc::frozen`；模块应在冻结前向候选 Registry 注册。

## 验证入口

记录绑定、原生构造、逻辑读写、契约导出与迁移的用例位于 [Serialization 测试](../../tests/serialization/)。

## 相关入口

- 公共聚合头：`include/caors/serialization.h`。
- 按职责拆分的公共头位于 `include/caors/serialization/`。
- 行为测试：`tests/serialization/`。
