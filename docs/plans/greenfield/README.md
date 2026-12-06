---
document_id: caors.greenfield.docs-index
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 从零设计统一文档索引 v0.07

以 v0.06 为基线，保留全部 16 模块候选详细设计及原型计划，定向修订 Data、Capability、Async（ADR-001–003）。设计有条件通过，尚未批准全面实施。原型执行进度见[开发计划](../greenfield-architecture.md)。

来源包为 `caors-greenfield-design-v0.07.zip`，SHA-256 为 `a62662a0ab15c662f129468a0ab672cb24dc3f7cc47392b5b4402f4ba44eda36`。下表使用固定主题路径，今后的设计修订由 Git 保留历史。交付范围见 [v0.10.0 版本页](../../versions/v0.10.0.md)，实施顺序与验收见[开发计划](../greenfield-architecture.md)。

## 阅读顺序

| 文档 | 范围 |
|---|---|
| [总体架构](architecture.md) | 候选设计 / 审查记录 |
| [全局契约](contracts.md) | 候选设计 / 审查记录 |
| [Base / Platform](base-platform.md) | 候选设计 / 审查记录 |
| [Memory / Containers](memory-containers.md) | 候选设计 / 审查记录 |
| [Identity / Core](identity-core.md) | 候选设计 / 审查记录 |
| [Data / Math](data-math.md) | 候选设计 / 审查记录 |
| [Diagnostics / Events](diagnostics-events.md) | 候选设计 / 审查记录 |
| [Execution / Async / Jobs](execution-async-jobs.md) | 候选设计 / 审查记录 |
| [Meta / Serialization](meta-serialization.md) | 候选设计 / 审查记录 |
| [Integration](integration.md) | 候选设计 / 审查记录 |
| [总体一致性审查](consistency-review.md) | 候选设计 / 审查记录 |
| [变更记录](design-changelog.md) | 候选设计 / 审查记录 |
| [实质性设计差异](design-delta.md) | 行为变化、代价及验证映射 |
| [技术原型验证计划](prototype-validation-plan.md) | P0/P1/P2 实验与验收 |
| [Codex 审查指南](codex-review-guide.md) | 独立审查与证据交付 |
| [架构决策记录](architecture-decisions.md) | ADR-001–003、证据与待验证事项 |

## 维护规则

统一快照版本，document_id 跨版本稳定。ZIP 仅包含当前活动 Markdown，无 sources 或历史映射。架构定义边界、契约定义行为、模块设计细化；冲突必须显式修订。设计、实施、验证状态独立。下一阶段为原型验证与设计收口，再制定总体实施计划。历史版本由外部归档保存。
