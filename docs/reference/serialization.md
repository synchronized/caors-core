<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Serialization

游戏配置和存档通过冻结的 `serialization::plan` 采集、构造、原地恢复或整值替换。已知类型的配置使用 Plan 读写普通 JSON 或 MessagePack。离线工具可单独使用历史 `data_schema`；需要在没有契约时交换任意 `core::value` 的工具可选择自描述格式。[Plan 接口](../../include/caors/serialization/plan_set.h) · [配置入口](../../include/caors/serialization/plan_io.h)

JSON 和 MessagePack 的原生对象便捷入口均须传入冻结 Plan。原生对象与不可变值之间使用 `plan.capture(ref)` 和 `plan.restore_into(ref, value)`。采集接受同代的只读借用，拥有型 Any 可以传 `borrow()`。`parse_json` 和 `parse_messagepack` 可独立解析格式。[旧格式入口](../../include/caors/serialization/operations.h)

静态 Codec 的 `make_value` 回调返回 `result<core::value>`。使用 `codec_ops` 的宿主和插件需一起重编译。

## 用冻结 Plan 读写普通配置

根登记 `plan_operation::capture | plan_operation::restore_into` 后，保存冻结计划集，从中取出 `plan`，并在执行期间持有计划集。JSON 和 MessagePack 入口可以直接接收原生配置对象：它们使用计划所属注册代和编译好的字段绑定，宿主原生类型须匹配根类型。已有同代 `meta::any_ref` 的动态调用方也可传入借用。

```cpp
auto loaded = caors::serialization::read_json_from(plan, config, json_text);
if (!loaded) return loaded.error().cause;
auto saved = caors::serialization::to_json(plan, config);
```

冻结记录的字段选择也覆盖显式登记的基类属性，绑定保存宿主到声明类的地址转换。记录写出稳定字段名，位置序列写成数组，枚举写登记名称。普通标识 `guid` 和类型标识 `type_guid` 均使用逻辑 GUID，JSON 将两者和身份引用写为字符串。可选字段缺失时原地恢复保留原值，显式 `null` 清空该字段。输入中的未知字段默认报错，可通过 `execution_options::ignore_unknown_fields` 跳过。普通 JSON writer 以可往返的十进制文本写出有限浮点数。64 位整数使用整数读写。`execution_options::max_bytes` 限制整份普通配置输入或输出的字节数，默认 64 MiB。

记录、标量、枚举、GUID、可选值和位置序列可直接写到格式后端。遇到关联容器、身份序列、带标记的分支、独占对象或自定义 Codec 时，普通配置入口按该根冻结的契约编解码逻辑值。读取先完成解析和预检，再原地恢复。解析或预检失败保留宿主原值；原生 setter 失败可能保留之前成功的写入。[配置往返](../../tests/serialization/value/plan_io_test.cpp) · [独占对象往返](../../tests/serialization/value/owned_object_test.cpp)

同一计划用 `to_messagepack(plan, host.as_const())` 写出字节，用 `read_messagepack_from(plan, host, bytes.view())` 读回。需要接收完整逻辑事件时可调用 `plan.write(logical_writer, host.as_const())`；`value_writer` 的 `finish()` 在收到一个完整根后交付值。外部 writer 在失败前可能已经收到部分事件。

公共 reader、writer 和 codec 回调可返回带有自定义标准分类的 `caors::error`。例如 `field_reader::begin_polymorphic_value` 以 `serialization::errc::unsupported` 请求回退到 Variant 读取，返回其他分类的同值错误会直接结束该次读取。

冻结 Plan 的 `writer` 以逻辑事件描述标量、字段、序列身份和标签等内容。普通配置可以直接写进调用方的缓冲区。需要保留完整逻辑值时使用 `value_writer`。

`open_json_reader(plan, text)` 和 `open_messagepack_reader(plan, bytes)` 返回拥有解析结果的 Reader。输入缓冲可以释放，`root()`、`find(name)` 和 `at(index)` 取得的节点则须在 Reader 存活时使用。普通记录和位置序列使用成员索引，带标签或身份等形状由冻结契约解码成不可变值。`value_reader` 可借用已有的 `core::value`，各后端都支持重复、乱序读取。

## 离线契约与格式往返

需要跨版本加载的资产从第一版起登记稳定的记录 GUID 和非零版本，并保存该版本的契约快照。宿主应能从资产或随附清单确定源快照。加载时用源快照解码，按相邻版本的 `record_revision` 改名或插入新增字段的值，再交给目标 Plan 恢复。持久化的属性路径用同一迁移规则映射。[两版 Plan 生成的存档用例](../../tests/serialization/value/record_migration_test.cpp)

用 `plan.export_schema()` 取得所选策略的独立快照。快照持有名称和节点，可描述递归记录、枚举别名、定长及身份序列、带类型约束的映射键、可空值和封闭分支。用 `encode_schema` 将快照写成逻辑值，再用任一自描述格式保存；`decode_schema` 检查版本和节点引用后重建快照。节点下标仅在该文档中有效。Codec 可提供静态 `data_schema schema()` 声明载荷。省略时采用 opaque 节点，验证器报告 `contains_opaque`，其内部仅检查通用结构与预算。[契约接口](../../include/caors/serialization/data_schema.h)

| 资产或工具输入 | 写出与读回 |
| --- | --- |
| 按源版本契约写出的普通 JSON 配置 | `encode_value_json(schema, value)`、`decode_value_json(schema, text)` |
| 已知契约的 MessagePack 存档 | `encode_value_messagepack(schema, value)`、`decode_value_messagepack(schema, bytes)` |
| 无 Schema 的逻辑值或契约快照 | 同名函数省略 schema 参数，读写带版本的自描述文档 |

普通 JSON 的字符串键映射写作对象，其他键写作键值对数组。身份元素写作 `{"$id":uuid,"$value":payload}`，全局分支用 `$type`，域内分支用 `$case`。二进制使用 Base64。普通配置只接受有限浮点；64 位整数由 CAORS 精确读写，跨仅支持双精度数值的工具时可选自描述格式。自描述 JSON 的整数载荷为十进制字符串。[历史配置用例](../../tests/serialization/value/data_schema_test.cpp)

自描述 MessagePack v1 的根为三项数组 `["caors.value", 1, node]`。GUID 使用类型号 1 的 fixext16，后随 16 个 GUID 字节。非负有符号整数写入 int64；无符号整数用无符号表示，浮点保留 f32/f64，二进制使用 bin。映射使用原生 map。复合节点的数组形式如下，空序列也带模式。[字节样本与往返用例](../../tests/serialization/messagepack/value_messagepack_test.cpp)

| 节点 | MessagePack v1 数组 |
| --- | --- |
| 记录 | `[0, type_guid, fields]`，匿名记录使用 nil GUID |
| 位置序列 | `[1, elements]` |
| 身份序列 | `[2, [[element_guid, value], …]]` |
| 全局分支 | `[3, type_guid, value]` |
| 域内分支 | `[4, domain_guid, case_id, value]` |

## 迁移存档字段和持久化路径

以完整历史快照和相邻修订调用 `record_migration::build(snapshots, revisions)`。每一步显式指定中间快照，由局部记录 GUID 和版本定位修改；外层记录可以沿用原版本。迁移校验源值和每一步的结果，编译后的链与注册表寿命独立。使用自定义回调时须保持其实现可用。[迁移接口](../../include/caors/serialization/record_migration.h)

只含版本化记录、标量和位置序列的旧调用方仍可使用 `export_record_schemas()` 和下例的双快照接口。完整快照使用 `export_schema()`，可保留未版本化记录的结构。

例如，玩家统计从 v1 升至 v2，`legacy_score` 改名为 `score`，并删除 `removed`。下面的 `historical_value` 是从存档读出的不可变 `core::value`，`override_path` 是宿主持久化的字段路径。

```cpp
namespace ser = caors::serialization;
ser::record_revision revision{stats_guid, 1, 2, {{"legacy_score", "score"}}, {"removed"}};
auto current_records = plan.export_record_schemas();
if (!current_records) return current_records.error().cause;
auto step = ser::record_migration::build(save_guid, old_records, *current_records, revision);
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

若未指定，Plan 先使用本注册代为类型登记的 `serialization::cap::codec`，再尝试推导唯一的默认表示。多项选择冲突时，`plan_error::candidates` 列出相关名称，嵌套字段可结合 `path` 定位。构建时会分别检查根请求的操作，缺少任一方向就返回失败。

## Plan 中的原生表达

原生类型通过 `meta::cap::representation` 声明单步表达类型，并通过 `.metadata(use_capability<meta::cap::representation>{})` 授权该转换用于存档。采集要求正向转换，
构造要求反向转换且表达值可构造；原地恢复还要求目标能够安装完整候选。计划支持多步表达链，
直接复用最终表达类型的逻辑形态及空值规则。转换失败向调用方传递错误。

### 元组的持久化

`meta::cap::tuple` 提供 pair 和 tuple 的反射访问。冻结 Plan 由业务类型登记存档形状。pair 可直接把两个成员登记为具名字段；异质 tuple 可用 `representation` 转换到具名 Record。空 tuple 可登记为空 Record，写成 `{}`。含只读成员的记录可以采集，构建恢复计划时会报告不可写的字段。

需要固定位置的数组时，同质元素可显式转换为 `std::array<T, N>`。长度或元素类型不匹配会使恢复失败。异质数组需要按其业务格式提供 `serialization::cap::codec`。[元组的冻结计划用例](../../tests/serialization/container/tuple_variant_test.cpp)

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

也可以从 `type.capability<serialization::cap::codec>()` 取得相同的类型句柄。
`codec.construct(input, resource)` 在指定资源上构造值，`codec.bind(host)` 的结果可调用
`write(out)`，就地恢复需要显式 `bind<meta::cap::access::read_write>(host)`。
绑定校验宿主的类型和注册代，插件分离后调用返回错误。直接调用使用逻辑 Reader/Writer，执行预算与 Schema 校验由冻结计划负责。

需要为结果对象分配存储时，类型化 Codec 可实现 `construct(reader_node, memory_resource*)`，并将收到的资源交给业务工厂。若同时提供单参数版本，绑定优先使用双参数版本。资源须活过所有从中分配的对象；直接调用时资源指针可以为空。使用单参数 `construct(reader_node)` 的 Codec 可以继续使用原签名。

对 `std::filesystem::path`、标准纳秒至小时的六种整型时长以及 `system_clock::time_point`，
包含 `caors/serialization/cap/codec/std.h` 后可用 `.capability(serialization::cap::codec::of<T>())`
显式登记。普通 JSON 和 MessagePack 中，路径使用 UTF-8 通用路径字符串，时长使用自身单位的有符号整数，
系统时间点使用 Unix epoch 毫秒，亚毫秒向零截断。超出时钟范围的输入会使恢复失败并保留原值。旧流式 Codec 延续原有路径编码。

这个 Codec 支持采集、构造和整值替换。额外请求就地恢复会使计划构建失败。为同一类型另外声明 `record` 时，Plan 使用记录字段。
透明 Optional 的内部 Codec 须声明 `nullable = false`，执行时也会拒绝其读写 Null。

写出端接受一个完整逻辑值的事件，记录、序列、映射须给出实际项数。读入端可按字段名或下标
借用子节点，借用仅在回调期间有效。Plan 的 Core Value 适配检查深度、节点、容器项数、
文本和二进制字节限制。自定义读取错误会传给调用方，并保留外层记录字段或容器元素的路径。

### 原生指针字段

`T*`、`std::unique_ptr<T>`、`std::shared_ptr<T>` 可以通过反射检查。冻结 Plan 只处理记录策略选中的属性，默认 `record{}` 只包含显式标记的字段。选中的字段若缺乏持久化策略，构建阶段即返回错误及字段路径。需要保存资源 ID 或对象 ID 时，为业务类型登记身份引用或 Codec。需要按值保存独占多态对象时，登记具体候选并使用 `core::owned_object<Base>`。若容器中独占指针的业务含义只是一个可空值，可在该注册代为元素类型显式选择 `representation`，并提供双向转换。[可空整数向量用例](../../tests/serialization/container/vector_test.cpp)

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
auto ref = caors::meta::any_ref::from(type, &source);
auto saved = root.capture(ref).value();
auto candidate = root.construct(saved).value();
auto restored = root.restore_into(ref, saved);
```

计划集拥有冻结注册代，`find()` 返回的根计划借用计划集。构建时逐项检查申请的操作；仅登记采集时允许只读 getter。数据成员在采集时只读借用，按值返回的 getter 只求值一次。`construct()` 值初始化同类型对象，成功时交付拥有对象的 `meta::any`。对象反射查询期间须保持注册代有效。`restore_into()` 需要同代、同类型的可写目标并保持根对象地址。

记录字段使用 `field{.required = true}` 声明必须出现。可选字段缺失时保留目标现值或新对象的初值。写入前会预检整棵记录的 GUID、字段与标量，包括同符号整数的原生范围和浮点宽度。未知字段默认报错，`execution_options::ignore_unknown_fields` 可显式忽略。`string_name` 默认只恢复已经驻留的名称，显式设置 `allow_intern` 方可新增名称。

`.property<&T::get, &T::set>("name")(field{})` 可登记 getter 和 setter。部分嵌套记录通过 setter 写回时，先读取已有子对象的副本，更新输入里出现的字段，再调用一次 setter。结构预检失败发生在原生写入之前。业务 setter 拒绝或抛异常时，构造候选由 RAII 销毁；就地恢复可能已写入先前字段。没有默认构造函数的现有对象仍可登记就地恢复。

需要用完整输入替换原值时，在根上登记 `plan_operation::replace`，然后调用
`root.replace(meta::value_ref::direct(ref), input)`。若目标是属性，可用
`meta::value_ref::property(binding, host)` 定位。执行先检查目标注册代、原生类型和写入权限，
再构造独立候选。缺失的可选字段沿用候选的构造初值。构造失败会返回原始错误，目标保持原值。
安装调用一次原生赋值或登记的 setter，目标属性的 getter 不参与此步骤。原生写入失败时，
目标状态遵循该赋值或 setter 的保证。

`std::vector<T, Alloc>`（可直接借用元素）和 `std::array<T, N>` 现在可作为位置序列根或记录字段。
元素类型须具有所申请的采集或构造资格。恢复时先检查序列模式、定长约束、全部元素与预算，
再独立构造每个元素。向量在目标分配器上准备完整结果并安装，数组逐元素赋值。
数组的原生赋值若抛异常，先前写入的元素可能已改变。属性 setter 接收完整集合，旧集合的 getter 不参与写回。
错误路径的序列下标从零开始。借用的 span 和使用代理的 `vector<bool>` 尚无这一默认策略。

有序和无序的唯一键映射（`map`、`unordered_map`）编码为 Core Map；对应的 `set` 和
`unordered_set` 编码为值全为 Null 的 Core Map。键的逻辑表示限于布尔、有符号整数、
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


这条入口目前支持标量、GUID 和嵌套记录。`encode_value_json()` 可将 Core 的十三类值写成 `caors.value` v1 文档，`decode_value_json()` 可独立读回。格式保留整数符号、浮点宽度、记录 GUID、序列身份和分支标签；整数载荷为十进制字符串，二进制载荷为 Base64。读取失败时可查询 `error().offset` 获取原文的字节位置。`value_json_limits` 控制文档字节、节点、逻辑深度、容器项数、字符串与二进制长度，`execution_options` 独立控制原生操作的预算、暂存资源与新对象资源。采用该格式的读写双方需同时切换入口。普通业务 JSON 通过对应契约的 `read_json_from(plan, object, text)` 读取。

## 设计目标

原生对象的持久化策略、字段集合和操作方向在注册代冻结时确定。一次执行只传入对应的 Plan、对象和执行选项。工具可独立保存逻辑值与契约，按版本规则迁移。兼容字段 Reader、Writer 和静态 Codec 可以独立调用。

## 核心概念

### 命名空间

序列化模块的推荐类型名位于 `caors::serialization` 命名空间，例如
`serialization::record`、`serialization::field_options`、`serialization::field_schema`、`serialization::context`、
`serialization::writer`、`serialization::reader`、`serialization::text_writer`、
`serialization::json_writer`、`serialization::json_reader`、`serialization::value_reader` 和
`serialization::codec_traits<T>`。
根命名空间提供 `to_json`、`read_json_from`、`to_messagepack` 和 `read_messagepack_from` 四个配置入口的别名。reader、writer、result 以及
`write_*_to()` 这类复用调用方 sink 的入口使用 `serialization::` 下的短名称。

### 文件组织

序列化模块按职责拆分公共头文件：

- `caors/serialization/field_schema.h` 提供后端能力标记和单个字段描述。写出对象从 `writer::begin_object()` 开始，实际字段由 `begin_field(field)` 逐个给出。读入对象可传预计字段数给 `reader::begin_object(count)`，用于预留暂存空间，实际成员数由输入决定。
- `caors/serialization/plan_set.h` 提供记录与字段元数据、冻结计划和执行选项。
- `caors/serialization/external_ref.h`：通用外部引用、函数表 resolver/collector 和继承接口适配器。
- `caors/serialization/types.h`：通用外部引用选项、对象工厂函数表、单次调度上下文和结果类型。
- `caors/serialization/schema_query.h`：序列化 schema 查询入口。
- `caors/serialization/writer.h`：`serialization::writer`、`serialization::text_writer` 和
  `serialization::json_writer`。
- `caors/serialization/reader.h`：`serialization::reader`。
- `caors/serialization/codec.h`：类型级 codec 扩展点，以及接入 `meta::capabilities` 的能力查询包装。
- `caors/serialization/dom_reader.h`：从不可变值读入的 reader 后端。
- `caors/serialization/json_reader.h`：从 JSON 文本范围直接读入的 reader 后端。
- `caors/serialization/operations.h` 提供 JSON 解析和不可变值的字段后端写出。
- `caors/serialization/plan_io.h` 提供冻结计划的 JSON 与 MessagePack 原生读写入口。
- `caors/serialization.h`：序列化模块聚合入口，包含序列化入口和 STL 容器 traits 适配。
- `caors/serialization/external_ref.h` 定义旧读写路径可配置的外部引用解析与收集接口。
- `caors/traits/*.h`：类型名、wrapper 和容器类扩展点主模板。
- `caors/meta/cap/intrinsic_traits.h`：STL/CAORS 容器、wrapper 和反射 traits 的适配聚合入口。

`src/caors/serialization/` 包含计划编译、采集与恢复、逻辑格式后端、契约与迁移实现。

### API 命名规则

序列化公开入口按“动作 + 方向 + 格式”命名，避免同一个函数名同时表达 reader、DOM、JSON 文本和输出
buffer：

- `to_xxx()`：从对象生成一个新的结果，例如 `to_json(plan, object)`。
- `serialization::write_xxx_to()`：把对象或 DOM 写到调用方提供的 sink，例如
  `serialization::write_value_to()`。
- `read_xxx_from()`：从调用方提供的 source 读入已有对象，例如 `read_json_from(plan, object, text)`。
- `parse_xxx()`：只表示把格式文本、流或路径解析为 DOM，不直接写入 C++ 对象。

原生对象读写复用已冻结的根计划。编译时选择类型与契约，执行时用 `execution_options` 指定资源和预算。

### API 速查

| API / 配置 | 用途 | 备注 |
| --- | --- | --- |
| `plan.capture(root)` | 采集不可变值 | 接受同代的可写或只读根借用 |
| `serialization::write_value_to(writer, value)` | 把不可变值写入 writer | 不依赖 C++ 对象实例 |
| `to_json(plan, object)` | 输出普通配置 JSON | 按根的冻结契约编码 |
| `plan.write(writer, root)` | 直接写到格式后端 | 支持直接写出的根可复用 JSON writer 的输出缓冲区 |
| `serialization::parse_json()` | 将 JSON 文本解析为不可变值 | 支持 parser 侧 `json_options` |
| `plan.restore_into(root, value)` | 从不可变值读回对象 | 按冻结契约预检并写回可写根 |
| `read_json_from(plan, object, text)` | 从普通配置 JSON 读回对象 | 按冻结契约解析、预检并恢复 |
| `serialization::execution_options` | Plan 单次执行的资源与预算 | 设置结果资源、暂存资源、逻辑深度和大小上限 |
| `serialization::context` | 兼容静态 Codec 的调用上下文 | 由使用该接口的回调解释其配置 |
| `json_options` | JSON 格式选项 | 由具体 reader、writer 或解析入口接收 |

自定义逻辑后端使用 `plan.write(writer, root)` 写出，使用 `plan.restore_into(root, reader.root())` 读取。原生记录通过 `constructor_binding` 或 `factory_binding` 声明构造参数，自定义 Codec 可实现 `construct(reader_node, memory_resource*)`。根的深度为 1，单次操作用 `execution_options::max_depth` 限制逻辑树深度。

### 查询原生记录和字段配置

用类型的 `metadata().find<serialization::record>()` 查询记录策略，用属性的 `metadata().find<serialization::field>()` 查询显式字段名、包含策略和必需标记。借用元数据的生命周期由所属注册代决定，卸载注册层后应通过有效句柄重新查询。

```cpp
auto record = type.metadata().find<caors::serialization::record>();
auto property = type.find_property("health");
auto field = property.metadata().find<caors::serialization::field>();
```

旧注册入口 `.serialization().field("health", "hp")` 在提交时校验属性，并记录兼容查询所需的登记标记。字段的公开选项仍可通过属性元数据取得。

### 兼容字段后端的选项

`field_schema` 继承 `field_options`，保存 `field_name`、`serialized_name`、`field_id`、版本区间和标志。独立后端通过 `features()` 声明支持的命名字段、数字字段、顺序字段及自描述格式。命名字段优先使用 `serialized_name`，留空时使用 `field_name`。数字字段以非零编号标识。冻结记录使用 `serialization::field` 定义逻辑字段名和必填约束，版本变化使用[相邻版本修订](#迁移存档字段和持久化路径)。

### 兼容字段写出后端

`field_writer` 接收 `begin_object()`、`begin_field(field_schema)` 等事件，`text_writer` 和 `json_field_writer` 接受按名称写出的字段。兼容静态 Codec 可以直接写入这些后端。`write_value_to(field_writer&, const core::value&)` 可以输出匿名记录；要求数字编号的后端会拒绝只有名称的字段。

### 兼容字段读入后端

`json_reader` 从文本读取，`field_value_reader` 从不可变值读取。兼容静态 Codec 可使用 `codec.bind(ref).read(context, reader)` 读取原生值。两个后端均可用 `context.config.polymorphic` 识别自定义类型和载荷字段，取得类型 GUID，进入和退出载荷。派生对象的创建和所有权转移按其冻结计划或业务工厂处理。[多态封装用例](../../tests/serialization/polymorphic/value_wrapper_test.cpp)

### JSON

JSON 字符串和字段名必须是有效 UTF-8。直接读取和 DOM 解析都检查原始字节与转义字符。
向 `json_writer` 写入非法字符串或字段名会返回错误，调用者可以在同一位置重试。

JSON 写出入口：

```cpp
auto text = caors::to_json(plan, instance);
```

用 `parse_json()` 取得不可变值。

```cpp
auto value = caors::serialization::parse_json(R"({"score":42})");
if (value) {
  const auto* score = value->find_field("score");
}
```

按冻结计划将完整 JSON 恢复到原生对象：

```cpp
auto status = caors::read_json_from(plan, instance, text);
```

文件与网络读取由宿主完成，解析入口只接收完整内存文本。

当前 JSON parser 支持对象、数组、字符串、整数、浮点、`true`、`false` 和 `null`。字符串支持常见转义、
完整 `\uXXXX` UTF-8 解码和 surrogate pair。字段 id 无法从 JSON 对象名表达，因此 JSON 读入主要按字段名匹配。

`json_options` 同时影响 JSON writer 和 parser：

- `pretty` / `indent`：writer 输出换行和缩进。
- `max_parse_depth`：parser 最大对象 / 数组嵌套深度，`0` 表示不限制。
- `allow_trailing_commas`：是否允许对象和数组末尾多一个逗号。
- `duplicate_key_policy` 默认为 `reject`。直接使用 JSON 后端或普通解析器时，可以显式选择 `use_first` 或 `use_last`；冻结 Plan 的记录读取拒绝重复字段。

旧静态 Codec 可用 `codec.bind(ref).write(context, field_writer)` 和 `codec.bind(ref).read(context, field_reader)` 验证自身的字段格式。

类型化 `json_reader` 扫描对象时，解码后的字段名由本次读取的暂存资源持有。比较字段名称和检查重复键的过程不会将输入文本写入进程驻留池。`parse_json` 和 `parse_messagepack` 把记录字段名保存为拥有式字符串。

### MessagePack

MessagePack 的 `str` 值与对象字段名必须是有效 UTF-8。写入非法文本会返回错误；
`encode_messagepack` 失败时释放临时缓冲区，结果只保存错误。

MessagePack 后端不依赖第三方库。`messagepack_writer` 实现通用 `serialization::writer`，对象字段按
序列化名称写为 map，数组和字典分别写为 MessagePack array 和 map。原生对象的读写使用同一冻结计划。

```cpp
auto bytes = caors::to_messagepack(plan, object);
if (bytes) {
  auto restored = caors::read_messagepack_from(plan, decoded, bytes->view());
}
```

`messagepack_options` 是 parser 自己持有的格式层限制，不进入 `serialization::context`。当前支持
null、bool、整数、float32/float64、字符串、数组和 map；冻结 Plan 直接写出时保留原生 float32/float64 的宽度。bin、extension 和
timestamp extension 尚未实现，遇到这些标记会返回 `serialization::errc::unsupported`。

MessagePack 接收完整 byte span，编码结果为拥有式内存字节缓冲区；不提供文件或流接口。

`messagepack_options` 的 `max_parse_depth`、`max_string_size` 和 `max_container_size` 会在对应分配前
限制嵌套深度、字符串字节数及单个 array/map 的元素数量，`0` 表示不限制。多字节整数和长度始终按
MessagePack 规定的大端字节序处理。

编码结果使用 `encode_messagepack` 指定的结果资源。解析器只在调用期间借用输入和 scratch 资源，返回的不可变值可在资源释放后继续读取。多余字节、截断和超限在写入原生对象之前报错。冻结计划先完成结构与字段预检，再原地写入；原生 setter 失败可能留下先前成功的写入。

### object pointers

冻结 Plan 通过 `meta::cap::identity_reference` 保存对象引用的稳定 GUID。宿主在自己的对象表中解析身份，多个引用和循环引用都可指向同一身份。需要按值保存派生对象时使用 `core::owned_object<Base>` 并登记候选类型。[身份引用](#plan-中的身份引用) · [原生指针字段](#原生指针字段)

### serialization codec

拥有型字符串、`guid` 和 `type_guid` 由冻结 Plan 的标量策略处理。借用的 `std::string_view` 需要显式登记只写 Codec 才能保存快照。

冻结 Plan 的扩展协议是 `serialization::cap::codec`。[自定义 Codec](#plan-中的自定义-codec) 说明登记、契约和三个读写方向。

直接使用兼容字段后端的类型可特化 `serialization::codec_traits<T>`，通过 `codec_of<T>()` 或 `find_codec(meta::type)` 取得静态 Codec。将它绑定到同类型的借用或拥有值后，可按已提供的方向调用 `write(context, field_writer)`、`read(context, field_reader)` 或 `make_value(context)`。读取前会检查宿主是否可写以及 `context` 是否满足该 Codec 的 `decode_requirement`。[静态 Codec 用例](../../tests/serialization/codec/custom_codec_test.cpp)

静态 Codec 通过 `can_write()`、`can_read()` 和 `can_make_value()` 报告各操作。它可以在 traits 上声明 `decode_requirement`。例如需要 `borrowed_storage` 的读回操作要求宿主提供稳定存储，条件不满足时返回 `unsupported`。独立调用静态 Codec 时可传入 `context`，类型化 Plan Codec 的内存分配则使用执行选项中的结果资源。

### 配置校验 schema

`serialization/config_validation.h` 提供独立的对象校验工具，从旧 `meta::context` 查找属性约束。需要这些约束的调用方可在加载配置后显式调用 `validate_config(config)`。冻结 Plan 的恢复和离线 `data_schema::validate` 均不会自动执行这些业务规则。

```cpp
struct texture_config {
  std::string format;
  int priority = 1;
};

caors::registration::type_<texture_config>("game.texture_config")
    .meta()
    .property("format", &texture_config::format,
              caors::meta::registration::required(),
              caors::meta::registration::non_empty(),
              caors::meta::registration::one_of({"json", "binary"}),
              caors::meta::registration::default_value("json"))
    .property("priority", &texture_config::priority,
              caors::meta::registration::range(1, 100),
              caors::meta::registration::default_value(1))
    .serialization()
    .commit();

texture_config config;
caors::serialization::apply_config_defaults(config);
// plan 由该配置类型的冻结注册代构建，options_value 符合其记录契约。
auto loaded = plan.restore_into(caors::meta::make_any_ref(plan.root_type(), config), options_value);
if (!loaded) return loaded.error().cause;
caors::serialization::config_validation_result result =
    caors::serialization::validate_config(config);
```

当前内置约定键包括：

- `required`：字段必须有有效值。对 typed C++ 对象来说，标量字段天然存在；字符串、`string_name`
  等空值会被视为缺少有效值。
- `non_empty`：字符串、`string_view`、`string_name` 等文本字段不能为空。
- `range_min` / `range_max`：数值字段范围。
- `one_of`：字符串字段允许值数组。
- `default_value`：通过 `apply_config_defaults(config)` 显式写回默认值。

校验结果会一次收集多条 `config_validation_diagnostic`。校验器从属性的类型化 metadata 中读取约束，见[属性约束](meta.md#属性约束)。
跨字段关系、条件约束和更完整 schema 策略仍放在后续路线图中。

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

当前 text/json writer 使用 `[[key, value], ...]` 的 pair 数组表示字典，因此可以支持非字符串 key。
DOM reader 同时接受 `core::value` 映射和键值对数组。独立 pair 和 tuple 的存档形状见[元组的持久化](#元组的持久化)。

冻结 Plan 的分支存档使用稳定标签。[Variant](#plan-中的-variant) 说明类型登记和分支切换。

### 读取不可变值

`serialization::parse_json` 和 `serialization::parse_messagepack` 返回 `result<core::value>`。保留根值即可借用字段，复制子值可独立持有其载荷。记录字段按名称规范排序，序列保留输入顺序。下面的代码读取配置里的分数。

```cpp
auto root = caors::serialization::parse_json(R"({"score":80})");
if (root) {
  if (const auto* field = root->find_field("score")) {
    const auto* score = field->content.get_if<std::uint64_t>();
  }
}
```

缺省配置下，解析为不可变记录遇到重复名称会报错。JSON 调用方可显式选择 `use_first` 或 `use_last`。MessagePack 解析为映射时检查键类型和重复键。直接按类型读取普通存档仍可按登记的序列化字段名查找。需要保留类型 GUID、序列身份或分支标记时使用自描述格式。[离线契约与格式往返](#离线契约与格式往返)

### 高级用法：序列化 schema 注册

序列化字段描述作为类型化元数据挂在对应 `meta::type` 上。业务类型通过统一 registration builder
挂载序列化 schema：

```cpp
caors::error status =
    caors::registration::type_<actor>("game.actor")
        .meta()
        .property("id", &actor::id)
        .property("health", &actor::health)
        .serialization()
        .field("id")
        .field("health")
        .commit();

if (status) {
  // 处理重复注册、缺失类型等错误。
}

caors::meta::type type = caors::meta::find<actor>();
const auto* policy = type.metadata().find<caors::serialization::record>();
```

记录策略和字段元数据指针借用所属注册代。重复注册同一个
类型会返回 `meta::registration_errc::duplicate_id`，已有注册数据保持不变。显式 `.field()` 必须能在提交时解析到
对应属性；兼容注册可通过 `serialization::contains(type)` 查询。序列化字段元数据推荐在启动期或
模块加载期完成；`meta::init_registry()` 只执行延迟注册并校验注册表，不会阻止后续继续注册。
进入只读运行期后可以调用 `meta::freeze_registry()` 冻结 primary 写入层，之后新的 schema 注册会返回
`meta::registration_errc::frozen`；插件 schema 应通过 registry layer 发布。

## 验证入口

记录绑定、原生构造、逻辑读写、契约导出与迁移的用例位于 [Serialization 测试](../../tests/serialization/)。

## 相关入口

- 公共聚合头：`include/caors/serialization.h`。
- 按职责拆分的公共头位于 `include/caors/serialization/`。
- 行为测试：`tests/serialization/`。
