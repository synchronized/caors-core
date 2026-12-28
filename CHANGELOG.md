<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 新增 [YAML 子集](docs/reference/serialization/formats.md#yaml-逻辑值)读写，支持按 Schema 和自描述格式处理逻辑值、保留注释的快照编辑以及原生计划读写。
- `value_sequence` 按模式分开存储。普通序列只保存值，身份序列保留每项的 GUID。
  公开字段 `mode` 和 `elements` 已移除，请使用 [序列只读接口](docs/reference/data.md)。
  普通序列的构建、解码与编辑也只暂存值。`value_sequence` 和 `sequence_builder` 的布局变更影响 C++ ABI，
  宿主、插件和动态库需一起重新编译，存档格式保持不变。
