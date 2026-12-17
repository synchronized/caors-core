<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 普通 JSON 将 GUID 和整数键的映射、集合写成对象，读取时仍接受键值对数组。只接受数组的旧读取端需先更新。自描述 JSON 和 MessagePack 的格式不变。
- 序列化计划支持使用具有明确标量或枚举契约的 Codec 作为映射和集合键，包括注册了 GUID Codec 的 `stable_type_id`。可用 `codec::member<&asset_id::value>()` 为 GUID 或整数包装注册标量表示。
