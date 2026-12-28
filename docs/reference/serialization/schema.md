<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 契约、存档版本与持久化路径

## 离线契约与格式往返

需要跨版本加载的资产从第一版起登记稳定的记录 GUID 和非零版本，并保存该版本的契约快照。宿主应能从资产或随附清单确定源快照。加载时用源快照解码，按相邻版本的 `record_revision` 改名或插入新增字段的值，再交给目标 Plan 恢复。持久化的属性路径用同一迁移规则映射。[两版 Plan 生成的存档用例](../../../tests/serialization/value/record_migration_test.cpp)

用 `plan.export_schema()` 取得所选策略的独立快照。快照持有名称和节点，可描述递归记录、枚举别名、定长及身份序列、带类型约束的映射键和集合元素、可空值和封闭分支。用 `encode_schema` 将快照写成逻辑值，再用任一自描述格式保存；`decode_schema` 检查版本和节点引用后重建快照。节点下标仅在该文档中有效。Codec 可提供静态 `data_schema schema()` 声明载荷。省略时采用 opaque 节点，验证器报告 `contains_opaque`，其内部仅检查通用结构与预算。[契约接口](../../../include/caors/serialization/data_schema.h)

| 资产或工具输入 | 写出与读回 |
| --- | --- |
| 按源版本契约写出的普通 JSON 配置 | `json::encode(schema, value)`、`json::decode(schema, text)` |
| 已知契约的 MessagePack 存档 | `messagepack::encode(schema, value)`、`messagepack::decode(schema, bytes)` |
| 无 Schema 的逻辑值或契约快照 | 同名函数省略 schema 参数，读写带版本的自描述文档 |

例如，工具需要保存 80 层的记录树时，可调用 `json::encode(root, {.max_depth = 80})`，读回时也要传入相同或更大的预算。MessagePack 使用同一选项。内存中的 `caors::value` 可独立组装，深度预算在每次格式读写时生效。预算范围见[格式参数](../../../include/caors/serialization/value_format.h)。

普通 JSON 将映射写作对象。字符串与枚举名称直接用作成员名，GUID 使用标准文本，有符号和无符号整数使用十进制文本。例如整数键映射写作 `{"7":"item"}`。整数键不接受前导加号、多余的前导零、负零和越界值。读取 GUID 和整数键时也接受 `[[7,null]]` 这样的键值对数组。解码后重复的键会导致读取失败。

`schema_set` 将集合写作普通 JSON 或 MessagePack 数组。例如整数集合写作 `[1,3]`，GUID 集合在 JSON 中使用 GUID 文本。写出按逻辑键排序，读入拒绝重复元素。数组的集合语义由契约指定，值全为 null 的映射仍按映射处理。

身份元素写作 `{"$id":uuid,"$value":payload}`，全局分支用 `$type`，域内分支用 `$case`。二进制使用 Base64。普通配置只接受有限浮点；64 位整数由 CAORS 精确读写，跨仅支持双精度数值的工具时可选自描述格式。自描述 JSON 的整数载荷为十进制字符串。[历史配置用例](../../../tests/serialization/value/data_schema_test.cpp)

自描述 JSON 和 MessagePack 在逻辑值含集合时写出 `caors.value` v2，其他值写出 v1。JSON 集合节点用 `{"$kind":"set","$value":[]}` 表示空集合，非空时数组中每项均为自描述节点。契约快照 `caors.schema` 单独编号，含引用声明时写出 v3，否则含集合时写出 v2，其余写出 v1。

自描述 MessagePack 的根为三项数组 `["caors.value", version, node]`。GUID 使用类型号 1 的 fixext16，后随 16 个 GUID 字节。非负有符号整数写入 int64；无符号整数用无符号表示，浮点保留 f32/f64，二进制使用 bin。映射使用原生 map。复合节点的数组形式如下，空序列也带模式。[字节样本与往返用例](../../../tests/serialization/messagepack/value_messagepack_test.cpp)

| 节点 | MessagePack 数组 |
| --- | --- |
| 记录 | `[0, record_guid, fields]`，匿名记录使用 nil GUID |
| 位置序列 | `[1, elements]` |
| 身份序列 | `[2, [[element_guid, value], …]]` |
| 全局分支 | `[3, tag_guid, value]` |
| 域内分支 | `[4, domain_guid, case_id, value]` |
| 集合（v2） | `[5, elements]` |

## 迁移存档字段和持久化路径

以完整历史快照和相邻修订调用 `record_migration::build(snapshots, revisions)`。每一步显式指定中间快照，由局部记录 GUID 和版本定位修改；外层记录可以沿用原版本。迁移校验源值和每一步的结果，编译后的链与注册表寿命独立。使用自定义回调时须保持其实现可用。[迁移接口](../../../include/caors/serialization/record_migration.h)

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

数据和路径共用同一份规则。即使本次存档缺少非必需字段，也可以按契约迁移指向它的路径。迁移检查源字段的种类、所属记录 GUID、必需字段和遍历预算，也检查将被删除的内容。目标可以新增非必需字段，缺失值由宿主或当前 Plan 按恢复语义处理。迁移失败保留原值，成功结果可交给当前 Plan 的 `restore_into` 或 `construct`。[存档与 Plan 恢复用例](../../../tests/serialization/value/record_migration_test.cpp)

路径可穿过固定或动态位置序列、身份序列、键值映射与带标记的分支。身份和键保留在路径中，元素是否存在由具体存档决定。声明式修订可改名、删除或给新字段插入默认值；自定义转换接管完整记录，内部路径由 `transform_path` 显式映射，缺少映射时返回 `unresolved`。[跨两次升级的路径用例](../../../tests/serialization/value/data_schema_test.cpp)

## 独立扫描身份引用

`schema_reference{domain, target}` 使用两个非空的 `stable_type_id` 表示引用域和声明目标类型。
快照将它编码为 `["reference", domain_guid, target_guid, "guid"]`。
`schema_reference::storage` 固定为 `value_kind::guid`。解码时缺少存储声明或存储名不为 `"guid"` 都会失败。
数据仍只保存目标实例的 GUID。
普通 GUID 不参与扫描。自描述数据也要随附契约，才能区分这两种语义。

```cpp
auto schema = decode_schema(schema_document).value();
auto hits = schema.scan_references(data).value();
for (const auto& hit : hits) {
  inspect(hit.id, hit.declaration.domain, hit.declaration.target,
          hit.location.path, hit.location.map_key);
}
```

调用方只需契约和逻辑值。扫描按数据顺序保留每次出现，跳过缺失的非必需字段、空可选值和 nil GUID。
结果拥有声明和路径。类型错误、超出校验预算或遇到不透明载荷时返回 `schema_error`，不交付部分结果。
映射键与值共用键路径，只有键本身的引用设置 `map_key`。资产解析、去重和依赖策略由上层处理。

## 引用位置与迁移

`scan_references` 分别报告每处非空引用，允许重复和未加载目标，不递归加载目标。
没有声明扫描契约的 Codec 返回 unsupported。可用 Record 或委托字段分别承载
`instance_path` 和 `object_id`。对同一输入调用 `reference_occurrence::locate`，
从字段、下标和分支恢复拥有型逻辑位置，核对最终 GUID。身份序列保存元素身份，
集合通过 `key_step` 保存元素本身，映射保存严格键。若 `map_key` 为真，引用是末步的键本身，普通 `read_path` 则读取映射值。
原始扫描文本不能单独作为另一个快照的持久地址。见[引用图测试](../../../tests/serialization/value/reference_graph_test.cpp)。

`record_migration::build` 按显式给出的相邻快照编译线性链。
声明式改名、删除和常量插入针对旧字段同时解释，拆分和类型转换可用整记录回调。
源数据先校验，每步在候选值上执行并校验目标，失败不修改输入。
源契约之外的字段会被拒绝。需要保留的扩展数据须在契约中声明并由转换显式带入。
跳过未知字段无法恢复原文。缺步拒绝，不搜索替代路线。

路径结果分别为 unchanged、remapped、removed 和 unresolved。
自定义转换缺少路径映射，或把非空尾部错误地映射成空路径时，返回 unresolved。
含插件回调时，可向 build 的第三参数传入宿主持有的模块所有者，最后一份链先析构回调、
再释放所有者。调用方自己的修订副本也必须在卸载前销毁。两参数入口由调用方保证代码寿命。
见[相邻迁移测试](../../../tests/serialization/value/record_migration_test.cpp)。

## 高级用法：序列化 schema 注册

业务类型在注册时给类型标注记录策略，给参与持久化的属性标注字段策略。

```cpp
caors::error status =
    builder.type<actor>("game.actor")
        .property<&actor::id>("id")(caors::serialization::field{})
        .property<&actor::health>("health")(caors::serialization::field{})
        .metadata(caors::serialization::record{})
        .commit();

if (status.failed()) {
  // 处理重复注册、缺失类型等错误。
}

auto registry = builder.build().value();
caors::meta::type type = registry.resolve<actor>();
const auto* policy = type.metadata().find<caors::serialization::record>();
```

记录策略和字段元数据指针借用所属注册代。重复注册同一个
类型会返回 `meta::registration_errc::duplicate_id`，已有注册数据保持不变。显式字段注解随属性一同登记，查询使用 `property.metadata().find<serialization::field>()`。序列化字段元数据推荐在启动期或
模块加载期完成。各模块向同一个构建器提交声明，宿主在 `builder.build()` 成功后创建 Plan。
