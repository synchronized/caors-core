<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Data

通过 `caors::data` 组件使用不可变值、稳定身份序列、路径和补丁；安装包可单独请求 `data`。公共类型和操作位于 `caors` 根命名空间。CMake 目标名保持不变。

`caors::value` 保存 null、布尔、有符号和无符号整数、两种浮点宽度、GUID、字符串、二进制、记录、序列、映射和带标记的值。记录按拥有的名称排序；映射键支持字符串、GUID、有符号及无符号整数，布尔值可作为条目内容；身份序列要求每项具有唯一非 nil GUID。文本和输入集合由值持有，子值可以独立持有。结构相等与进程内哈希区分数值种类，同种浮点的 NaN 相等。[值类型公共头](../../include/caors/data/value.h)

使用 `caors::value::text(input)` 从 `std::string_view` 创建文本。它返回 `result<value>`，保留空串和内嵌零字节；非法 UTF-8 返回 `caors::errc::invalid_argument`。字符串映射键复用同一入口。记录创建和 builder 的 `insert`、`set` 同样检查字段名，失败时保留原记录。游戏可根据错误决定提示、重试或按已知编码转码。任意字节使用 `caors::shared_byte_buffer` 创建二进制值。

需要逐项编辑时使用 `record_builder`、`sequence_builder` 或 `map_builder`。记录构建器拥有字段名称，
插入重复项或修改缺失项时返回错误。序列构建器按位置编辑并校验元素身份。映射严格区分有符号和无符号键。
`std::move(builder).build()` 在校验后发布独立值并清空构建器；发布后的值可活过暂存资源。[构建器公共头](../../include/caors/data/builder.h)

`numeric_cast<T>(value)` 可显式转换四种数值。只有目标类型能精确表示输入时才成功；
调用方可区分错误种类、越界、精度损失、带小数部分和非有限值转整数。整数转浮点按有效位判断，
例如 16,777,217 转成 `float` 会返回精度错误，16,777,218 可以精确表示。[数值转换公共头](../../include/caors/data/numeric.h)

`caors::read_path` 返回拥有的子值，`caors::replace_path` 返回新根。字段、序列位置、元素身份、映射键与分支标记均严格匹配；失败结果记录具体步序和原因。空路径指向整棵树。[路径公共头](../../include/caors/data/path.h)

`caors::diff(before, after)` 生成确定性的补丁，`apply_patch(before, patch)` 返回修改后的新根。
带预算的 `diff(before, after, {.max_work = n})` 对值比较、容器扫描、路径复制和身份序列槽位移动计费。超限返回 `diff_errc::work_limit`，调用方可以提高额度重试或自行选择存快照。额度衡量结构工作量，字节比较和分配耗时需另行评估。
需要撤销时使用 `apply_patch_with_inverse`，将返回的 `inverse` 应用于同次返回的 `output`。
批中任一步失败，错误包含从零开始的操作序号和路径步序，原树保持有效。
可用 `test_value{expected}` 在修改前检查当前值。例如先校验生命值仍为 10，再替换为 8。校验观察同批之前的修改，按值种类和逻辑内容比较。值不符返回 `path_errc::value_mismatch`，定位路径失败则保留原路径错误。校验成功无需撤销。

八种操作覆盖整值替换、记录字段和映射键的插入与移除，以及序列元素的插入、移除和移动。
容器操作的路径指向容器；替换的路径指向被替换值。源元素在位置序列中按下标、在身份序列中按 GUID 定位。
每步均使用先前步骤生效后的顺序。插入允许使用末尾下标，移动的目的下标表示元素在移动完成后的位置。
例如，长度为 3 的序列从 0 移到 2，会把首项放在末尾。[补丁公共头](../../include/caors/data/patch.h)


`caors::identified_sequence<T>` 由调用方给每个元素指定唯一、非空的 GUID。重排只移动 GUID 的顺序，已有元素的地址保持稳定。例如技能列表调序后，仍可按技能 GUID 修改原来的条目。只需要按位置访问时可直接使用 `containers::vector<T>`。[身份序列公共头](../../include/caors/data/identified_sequence.h)
