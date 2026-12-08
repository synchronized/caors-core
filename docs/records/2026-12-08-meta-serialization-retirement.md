<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Meta 与序列化接口退役核对

2026-12-08 在 `feature/v0.10-foundation` 的 `7d19cc79` 上清理类型注册候选后，核对两个模块的类型、别名、函数、成员方法与枚举项。

## 扫描范围

按 C++ 语法树提取 `include/caors`、`src/caors` 下两个模块及聚合头中的具名声明，覆盖 Meta 189 个文件、序列化 62 个文件。再用仓内自有 C/C++ 源码核对标识符，包括适配器、测试、插件和示例。对低引用候选逐项区分声明、实现、调用和约定式使用；对枚举另查限定名、实际产生位置和错误文本映射。同名重载、宏展开、标准库隐式使用以及仓外调用不能仅靠标识符计数判定。文件数包含此次注册层调整。

## 已清理

| 内部符号 | 判定依据 |
| --- | --- |
| `meta::detail::pending_type` | 唯一数据成员是 `type_data`。直接注册与分阶段注册现在各自持有同一种候选记录。记录负责自身校验，注册层处理方法选项和协议绑定。成功写入索引后才把候选移入注册表。 |
| `meta::detail::make_type_data<T>` 的四个重载 | 两个字符串视图重载只转调另外两个重载。构建器和注册表均无调用，去掉后候选构造只需要类型 ID、名称和内存资源。 |
| `meta::detail::registry_access::state_resource` | 仓内只找到定义。注册表仍持有管理自身状态的资源，构建器通过现有资源接口构造候选。 |

## 已退役的公开接口

`field_reader` 和 `field_writer` 各移除了字典、条目、键和值的八个 `begin/end` 回调。随之删除 JSON 读端的字典扫描与上下文栈，以及 MessagePack 写端的字典阶段状态。自定义后端迁移见[变更记录](../../CHANGELOG.md#unreleased)。

## 已确认的公开接口取舍

| 候选 | 决定与依据 |
| --- | --- |
| `meta::registration_errc::already_exists` | 值为 6，Meta 仅在错误分类中把它转成文本。实际冲突返回具体的重复项错误。已移除枚举名，数值 6 留空，旧诊断仍显示原文本。序列化的同名错误在 Plan 编译与 Map 恢复中均有返回点。 |
| `cap::proxy` 中的 `dispatch_type`、`slot_type`、`free_function_dispatch` | 保留为公开的模板扩展接口。前两者供调用方查询分派类型和槽位类型，后者提供自由函数来源。[Proxy 编译期用例](../../tests/meta/capability/capability_test.cpp)覆盖这三种用法。 |

字段后端接口可对照[读入](../../include/caors/serialization/detail/field_reader.h)和[写出](../../include/caors/serialization/detail/field_writer.h)。逻辑 Map 分别见 [JSON 值编码](../../src/caors/serialization/json/value_json.cpp)、[MessagePack 值编码](../../src/caors/serialization/messagepack/value_messagepack.cpp)和 [Plan 恢复](../../src/caors/serialization/plan/plan_restore.cpp)。

## 已排除的候选

- `cap::detail::keyed_iterator` 中的 `iterator_category` 与 `iterator_concept` 供标准迭代器 traits 和 ranges 读取。仓内无需直接拼写这两个名字。
- `format_features::none` 表示空标志集合，`numeric_fields` 在自定义字段后端测试中使用。保留两者。
- `registry::validate_type`、`commit_type`、`stage_type` 分别用于预检、检查依赖后直接发布和暂存候选。分阶段注册允许先声明引用、到构建时统一验证；合并三个入口会掩盖这个区别。

## 本机验证

候选接口定稿后，在 `a11a6d38` 基线上重建 Windows x64 clang-cl 共享 Release，运行全部 132 项 CTest 通过。注册视图用例检查旧数值 6 的诊断文本及相邻错误码；能力用例在编译期检查自由函数来源、分派类型和槽位类型。

Windows clang-cl Release 构建成功。覆盖 Meta、注册、序列化、组件消费、插件寿命、公共头和场景宿主的 44 项 CTest 全部通过，另有 2 项头文件依赖检查通过。Emscripten 静态 Release 通过 `caors.web.protocol`。本次验证使用当前头文件重新构建调用模块；旧二进制插件兼容性未验证。

移除字段字典回调后，在 Windows clang-cl Release 重新构建，序列化、组件消费、插件寿命、场景宿主、公共头和依赖边界共 17 项 CTest 全部通过。其中包含[原生映射的采集与恢复](../../tests/serialization/container/associative_test.cpp)和[JSON、MessagePack 的 Map 键及往返](../../tests/serialization/messagepack/map_key_test.cpp)。
