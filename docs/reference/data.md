<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Data

通过 `caors::data` 组件使用不可变值、稳定身份序列、路径和补丁；安装包可单独请求 `data`。公共类型和操作位于 `caors` 根命名空间。CMake 目标名保持不变。

`caors::value` 保存 null、布尔、有符号和无符号整数、两种浮点宽度、GUID、字符串、二进制、记录、序列、映射、集合和带标记的值。记录按拥有的名称排序；映射键支持字符串、GUID、有符号及无符号整数，布尔值可作为条目内容；身份序列要求每项具有唯一非 nil GUID。文本和输入集合由值持有，子值可以独立持有。结构相等与进程内哈希区分数值种类，同种浮点的 NaN 相等。[值类型公共头](../../include/caors/data/value.h)

使用 `caors::value::text(input)` 从 `std::string_view` 创建文本。它返回 `result<value>`，保留空串和内嵌零字节；非法 UTF-8 返回 `caors::errc::invalid_argument`。字符串映射键复用同一入口。记录创建和 builder 的 `insert`、`set` 同样检查字段名，失败时保留原记录。游戏可根据错误决定提示、重试或按已知编码转码。任意字节使用 `caors::shared_byte_buffer` 创建二进制值。

普通序列可直接用 `value::sequence(std::span<const value>)` 复制输入，仅保存各项的值。
`value::sequence(mode, elements)` 支持两种模式，普通序列要求每项的 GUID 为 nil。

用 `value::as_sequence()` 借用序列。`seq->mode()` 在空序列上也能区分普通和身份模式。通过 `size()`、`empty()` 查询长度和空状态。已知下标有效时可用
`(*seq)[i]`，否则用 `seq->at(i)`。越界返回空指针，合法的 null 值仍有地址。
`seq->identity_at(i)` 越界时返回空，普通序列的有效元素返回 nil GUID。
`seq->index_of(id)` 线性查找身份，普通序列、nil 或未找到时返回空。

`for (const auto& item : seq->values())` 按顺序借用每个 `const value&`，不要求元素连续。
遍历期间须保留持有该序列的值。要独立保存某个子值，可复制该值。

同一批编辑共用临时资源时，可用 `caors::value_builder builders{&scratch}`。
用 `builders.record(type)`、`builders.sequence(mode)`、`builders.map()` 和 `builders.set()` 创建各自的编辑器。
工厂可以先销毁，借用的资源须活到最后一个编辑器销毁。发布的值独立持有数据。

需要逐项编辑时使用 `record_builder`、`sequence_builder`、`map_builder` 或 `set_builder`。记录构建器拥有字段名称，
插入重复项或修改缺失项时返回错误。序列构建器按位置编辑并校验元素身份。映射严格区分有符号和无符号键。
`std::move(builder).build()` 在校验后发布独立值并清空构建器；发布后的值可活过暂存资源。[构建器公共头](../../include/caors/data/builder.h)

`caors::value::set(elements)` 创建按键序排列的唯一集合。`as_set()` 返回借用的 `value_set`，其 `elements` 持有元素。集合元素与映射键支持相同的类型，重复元素会导致构造失败。
用 `key_step` 按元素读取，不能沿这一步直接替换元素。变更元素时先移除再插入，差异和撤销使用 `set_remove` 和 `set_insert`。

`numeric_cast<T>(value)` 可显式转换四种数值。只有目标类型能精确表示输入时才成功；
调用方可区分错误种类、越界、精度损失、带小数部分和非有限值转整数。整数转浮点按有效位判断，
例如 16,777,217 转成 `float` 会返回精度错误，16,777,218 可以精确表示。[数值转换公共头](../../include/caors/data/numeric.h)

`caors::read_path` 返回拥有的子值，`caors::replace_path` 返回新根。字段、序列位置、元素身份、映射键与分支标记均严格匹配；失败结果记录具体步序和原因。空路径指向整棵树。[路径公共头](../../include/caors/data/path.h)

`caors::diff(before, after)` 生成确定性的补丁，`apply_patch(before, patch)` 返回修改后的新根。
### 差异输出预算

带预算的 `diff(before, after, {.max_work = n})` 对值比较、容器扫描、路径复制和身份序列槽位移动计费。超限返回 `diff_errc::work_limit`，调用方可以提高额度重试或自行选择存快照。额度衡量结构工作量，字节比较和分配耗时需另行评估。

四参数 `diff(before, after, limits, max_operations)` 在加入每项前另查输出操作数。
超过上限返回 `diff_errc::output_limit`，不交付部分补丁。上限为零仍允许空差异。
身份序列在为索引申请空间前先扣扫描额度，索引、路径和候选补丁仍会分配内存，
操作数也不衡量单项引用的载荷大小。输入输出字节应由[格式层](serialization/formats.md#格式用途和预算)
分别限制。Diff 没有总分配硬上限或实时保证。逆序补丁只针对成功产生的不可变候选，
不承诺外部对象或一批领域操作的原子提交。
需要撤销时使用 `apply_patch_with_inverse`，将返回的 `inverse` 应用于同次返回的 `output`。
批中任一步失败，错误包含从零开始的操作序号和路径步序，原树保持有效。
可用 `test_value{expected}` 在修改前检查当前值。例如先校验生命值仍为 10，再替换为 8。校验观察同批之前的修改，按值种类和逻辑内容比较。值不符返回 `path_errc::value_mismatch`，定位路径失败则保留原路径错误。校验成功无需撤销。

写入操作覆盖整值替换、记录字段、映射键和集合元素的插入与移除，以及序列元素的插入、移除和移动。
容器操作的路径指向容器；替换的路径指向被替换值。源元素在位置序列中按下标、在身份序列中按 GUID 定位。
每步均使用先前步骤生效后的顺序。插入允许使用末尾下标，移动的目的下标表示元素在移动完成后的位置。
例如，长度为 3 的序列从 0 移到 2，会把首项放在末尾。[补丁公共头](../../include/caors/data/patch.h)

## 身份序列锚点

对带 GUID 的序列，使用 `sequence_anchor` 保存位置。首尾位置不指定 GUID，
`before` 和 `after` 要求提供当前仍存在的元素身份。位置序列继续使用下标。

```cpp
using namespace caors;
const sequence_anchor anchor{sequence_anchor_kind::after, neighbor};
auto op = make_sequence_move(current, source, anchor);
if (op) {
  auto result = apply_patch(current, value_patch{{{}, *op}});
  // 根据 result 决定是否发布新根。
}
```

`make_sequence_insert(current, anchor, element)` 使用当前顺序的插入位置。
`make_sequence_move` 先排除源，再计算移动的最终下标。例如将 A 移到 C 之前，
序列从 A、B、C 变为 B、A、C，目的下标为 1。两个函数都只生成已有补丁操作。
前序编辑改变顺序后，应对新值重新解析锚点。身份缺失返回 `missing`，
自引用或非法 GUID 返回 `invalid_key`，插入重复身份返回 `duplicate`。
调用方决定如何处理冲突。

`caors::identified_sequence<T>` 由调用方给每个元素指定唯一、非空的 GUID。重排只移动 GUID 的顺序，已有元素的地址保持稳定。例如技能列表调序后，仍可按技能 GUID 修改原来的条目。只需要按位置访问时可直接使用 `caors::vector<T>`。[身份序列公共头](../../include/caors/data/identified_sequence.h)

## 持久逻辑路径

`encode_value_path` 将路径写为仅含 `caors.path.v1` 字段的无类型记录，字段内容是位置序列。
每一步使用单字段无类型记录。选择自描述 JSON 或 MessagePack 保存这个值，
读取后调用 `decode_value_path`。读取外部文档时先设置格式解析的大小与深度预算。

| 字段 | 逻辑值 |
| --- | --- |
| `property` | UTF-8 逻辑名称，保留点号、斜杠和内嵌零 |
| `index` | 无符号 64 位下标，解码时必须能装入本机 `size_t` |
| `identity` | 非空 GUID |
| `key` | 原始键，区分有符号整数、无符号整数、字符串和 GUID |
| `tagged` | 完整全局或域内标记，内容限定为 null |

未知版本、字段形状或步骤种类会被拒绝。失败返回零起始步序，文档根错误记为零。
原生类型句柄和借用地址不进入路径。使用 Meta 时须基于当前注册代和访问权限重新定位。
