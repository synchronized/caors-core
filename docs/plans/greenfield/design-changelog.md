---
document_id: caors.greenfield.changelog
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 变更记录

## v0.07 — 2026-12-06

- ADR-001：补齐 f32/f64、NaN/Inf、Tagged 与路径，明确无损格式及 Schema。
- ADR-002：撤回通用 Capability GUID/版本要求，保留 type_id。
- ADR-003：现有续体预约为基线，P05-A 满载关闭排空。
- 同步 R15–R17、P03/P05/P12、Delta、索引和 Codex 指南；未执行原型。

## v0.06 — 2026-12-06

- 新增 Design Delta、Prototype Validation Plan、Codex Review Guide。
- 保留 v0.05 候选架构与契约，不冻结 API；所有原型未执行。
- 更新统一版本、索引及相对链接；无历史源文件。

## v0.05 — 2026-12-06

- 保留 v0.04 基础设计正文，补齐 Identity/Core、Data/Math、Diagnostics/Events、Execution/Async/Jobs、Meta/Serialization、Integration。
- 新增总体一致性审查，记录 14 项问题及处理状态；明确 Core unique_ptr 不新增、数学 traits 单一来源、Memory 内部白名单权威层次。
- 统一活动文档版本及索引；无历史源文件；不进入实施。

## 历史摘要

v0.01 总体架构初稿；v0.02 架构收口与基础契约；v0.03 统一文档快照及 Base/Platform；v0.04 Memory/Containers，移除 sources 和来源映射。
