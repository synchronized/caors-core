<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 字段后端、JSON、YAML 与 MessagePack

## 字段后端

冻结计划按 `serialization::field` 的配置确定逻辑字段名和必填约束。后端的 `begin_field(std::string_view name)` 接收最终字段名，名称只在调用期间有效。后端若要跨调用保存名称，须自行复制。版本变化使用[相邻版本修订](schema.md#迁移存档字段和持久化路径)。

写出对象从 `field_writer::begin_object()` 开始，每个字段依次调用 `begin_field(name)`、写值、`end_field()`，最后调用 `end_object()`。JSON 和 MessagePack 使用非空 UTF-8 字段名。

读入时，`field_reader::begin_object(count)` 的参数只提示暂存容量。计划通过 `field_name_at(index)` 枚举实际输入，按名称匹配后直接将计划中的字段名传给 `begin_field`，无需驻留该名称。

## YAML 逻辑值

链接 `caors::serialization_format` 并包含 [caors/serialization/yaml.h](../../../include/caors/serialization/yaml.h)。
`caors::serialization::yaml` 提供两组入口，调用方明确选择文档格式。

| 格式 | 写出 | 读取 |
| --- | --- | --- |
| 普通资产 | `yaml::encode(schema, value)` | `yaml::decode(schema, text)` |
| 自描述 | `yaml::encode(value)` | `yaml::decode(text)` |

普通资产由 `data_schema` 决定标量类型。以下示例假设 `code` 是字符串，`hp` 是整数。
读取后 `code` 保留前导零。将 `hp` 写成 `"100"` 或 `0100` 会失败。

```yaml
code: 0012
hp: 100 # 初始生命值
```

自描述格式使用 `caors.value` 信封，有集合时写 v2，否则写 v1。缺少信封时不会自动切换到普通资产模式。
两种入口均返回独立拥有的结果。读取错误的 `offset` 按原始输入字节计。

输入限 UTF-8 单文档子集，支持空格缩进的块映射和序列、单行流式集合、单引号、JSON 双引号转义及
`|`、`|-` 文本。映射冒号后需空格或换行。拒绝重复键、锚点、别名、显式标签和折叠文本。
普通值的 `encode` 使用单行流式集合，`encode_block` 使用两格缩进。两者都给字符串加双引号，逻辑值不保存注释和排版。
`value_format_limits` 控制逻辑预算，包含信封的语法树另有 256 层上限。
块式写出先生成流式文本再排版，两个阶段都受字节预算限制。

### 保留注释的资产编辑

包含 [yaml/document.h](../../../include/caors/serialization/yaml/document.h)，用
`yaml::decode_document(schema, text)` 读取普通资产。成功后 `doc.root()` 和 `doc.annotations()`
分别借用当前快照的数据和注释。块式根集合首项前紧邻的注释属于首项，空行隔开的头注以及文末注释属于文档。

`doc.apply(patch)` 按顺序应用 `value_patch` 并返回新快照。保留原快照即可撤销整批编辑。
空根集合展开为块式集合时，行尾注释转为用空行隔开的文档头注。嵌套集合末项之后、与集合内容同一缩进的独立尾注属于集合，清空集合后仍保留。
移动位置序列元素时注释跟随元素，删除时一起移除，同名重建不继承旧注释。
替换值保留该位置的注释并移除旧子树的注释。补丁失败不产生部分结果。
用 `yaml::encode(schema, doc)` 校验编辑后的数据并按块式保存。原始引号、空行和字段顺序可能变化。

记录字段按名称关联注释，位置序列按下标跟踪移动。对象形式的 Map 使用解码后的键，
Set 使用元素本身。两者都通过 `key_step` 定位，排序不影响注释，移除后再插入相同键不会恢复旧注释。
身份序列按 GUID 定位。`annotation::target` 区分整个元素、`$id` 和 `$value` 上的注释。
无法绑定到逻辑路径的注释以及非空根流式集合的行尾注释会导致文档读取失败。普通值读取不保留注释。

### 原生对象

链接 `caors::serialization_native` 并包含 [yaml/plan.h](../../../include/caors/serialization/yaml/plan.h)。
`yaml::encode(plan, host)` 采集原生对象并写出块式文本。
`yaml::open_reader(plan, text)` 返回拥有解析结果的 Reader。
`yaml::restore_into(plan, host, text)` 解析和预检成功后才开始写入宿主，原生写入的失败语义遵循冻结计划。

## 格式用途和预算

Authoring 可用具名字段的普通 JSON，Runtime 可按冻结契约读取普通 MessagePack。
Wire 需要双方约定契约或使用自描述信封。直接 Reader、Writer 或领域 Codec 可独立使用，
无需先构造整棵 Value。普通传输字节不保证适合作为 Canonical 输入。

自描述 JSON 和 MessagePack 的 `value_format_limits` 限制单次输入或输出字节、
逻辑节点、深度、单个集合项数、单个字符串和二进制长度。根深度为 1，深度选项最大 256。
普通契约读取跳过未知字段时仍检查物理结构。直接接口各有选项，例如 JSON 的解析深度，
MessagePack 的解析深度、字符串和集合大小，不能假设所有入口共享上述限额。

编码器可能在写出部分内容后才拒绝超限，JSON 解析还有分词和临时存储成本。
这些限制无法约束累计分配、峰值内存或 CPU 时间。处理不可信数据时，宿主仍须限制输入、
资源与执行时间。验证见[读写预算测试](../../../tests/serialization/value/format_limits_test.cpp)。

## 规范编码

`caors/serialization/canonical.h` 中的 `serialization::canonical::encode` 复用
`caors.value` 自描述 MessagePack 的[版本选择规则](schema.md)。集合按键序编码，输入顺序不影响结果。浮点零取正零，NaN 按宽度取大端
`7fc00000` 或 `7ff8000000000000`，保留无穷的符号。整数符号、浮点宽度、
严格键种类、序列模式与元素身份、Tag 域及分支均参与编码。沿用 Value 的字段字节序和
严格键排序，合法 UTF-8 不做 Unicode 归一化。普通 MessagePack 写出仍保留浮点位。

`canonical::fingerprint` 从契约根按广度优先首次发现顺序编号，仅含可达节点。
字段按名称、映射按键再值、分支按全局 GUID 或域和局部编号访问，保留共享与递归边。
枚举名称及别名使用冻结契约的排序。对 ASCII 字节 `caors.schema.fingerprint.v1`
（无尾零）和重编号后 `encode_schema` 文档的规范字节依次计算 SHA-256。
文档自身可保留任意节点编号，不能直接当作摘要。

摘要覆盖快照内的类型、版本、必需性、长度、身份和可空性等约束。
快照未表达的领域默认值、引用解析规则和 opaque 回调行为由宿主另行版本化；
不能单靠摘要判定这些行为兼容。Native 地址、ABI 与 UI 元数据不参与计算。
`check_fingerprint` 在版本相同而摘要不同时也返回 `schema_mismatch`。
摘要计算会构造规范图和文档，编码阶段沿用默认格式预算。
见[跨平台固定向量](../../../tests/serialization/value/canonical_test.cpp)。

## JSON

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
完整 `\uXXXX` UTF-8 解码和 surrogate pair。JSON 对象按字段名匹配。

`json::options` 同时影响 JSON writer 和 parser：

- `pretty` / `indent`：writer 输出换行和缩进。
- `max_parse_depth`：parser 最大对象 / 数组嵌套深度，`0` 表示不限制。
- `allow_trailing_commas`：是否允许对象和数组末尾多一个逗号。
- `duplicate_key_policy` 默认为 `reject`。直接使用 JSON 后端或普通解析器时，可以显式选择 `use_first` 或 `use_last`；冻结 Plan 的记录读取拒绝重复字段。

类型化 `json::field_reader` 扫描对象时，解码后的字段名由本次读取的暂存资源持有。比较字段名称和检查重复键的过程不会将输入文本写入进程驻留池。`json::parse` 和 `messagepack::parse` 把记录字段名保存为拥有式字符串。

## MessagePack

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

`messagepack::encode_plain` 将整数和字符串集合写成数组。`parse` 将数组读成位置序列。需要保留集合类型或读写 GUID 集合时，使用[带契约或自描述的入口](schema.md)。

MessagePack 接收完整 byte span，编码结果为拥有式内存字节缓冲区；不提供文件或流接口。

`messagepack::options` 的 `max_parse_depth`、`max_string_size` 和 `max_container_size` 会在对应分配前
限制嵌套深度、字符串字节数及单个 array/map 的元素数量，`0` 表示不限制。多字节整数和长度始终按
MessagePack 规定的大端字节序处理。

编码结果使用 `messagepack::encode_plain` 指定的结果资源。解析器只在调用期间借用输入和 scratch 资源，返回的不可变值可在资源释放后继续读取。多余字节、截断和超限在写入原生对象之前报错。冻结计划先完成结构与字段预检，再原地写入；原生 setter 失败可能留下先前成功的写入。

## 读取不可变值

`serialization::json::parse` 和 `serialization::messagepack::parse` 返回 `result<caors::value>`。保留根值即可借用字段，复制子值可独立持有其载荷。记录字段按名称规范排序，序列保留输入顺序。下面的代码读取配置里的分数。

```cpp
auto root = caors::serialization::json::parse(R"({"score":80})");
if (root) {
  if (const auto* field = root->find_field("score")) {
    const auto* score = field->content.get_if<std::uint64_t>();
  }
}
```

缺省配置下，解析为不可变记录遇到重复名称会报错。JSON 调用方可显式选择 `use_first` 或 `use_last`。MessagePack 解析为映射时检查键类型和重复键。直接按类型读取普通存档仍可按登记的序列化字段名查找。需要保留类型 GUID、序列身份或分支标记时使用自描述格式。[离线契约与格式往返](schema.md#离线契约与格式往返)
