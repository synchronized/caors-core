<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 规范编码和契约指纹统一使用 `serialization::canonical`。`encode` 支持集合及其嵌套值。
- 普通 JSON 将 GUID 和整数键的映射写成对象，读取时也接受键值对数组。
- Data、Schema 和冻结计划独立表示 Set。普通 JSON 和带契约的 MessagePack 使用元素数组。含集合的自描述值和含集合节点的契约快照分别使用 v2。
- 逻辑 `writer` 增加 `begin_set` 和 `end_set`，默认返回 `unsupported`。宿主与插件需使用一致的头文件和运行库重新构建。
- 序列化计划支持使用具有明确标量或枚举契约的 Codec 作为映射和集合键，包括注册了 GUID Codec 的 `stable_type_id`。可用 `codec::member<&asset_id::value>()` 为 GUID 或整数包装注册标量表示。
