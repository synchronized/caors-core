<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 增量演进与交接

AFR23 适用。CAORS 原地演进，优先保留和复验。Granit 与 Gneiss 的重建政策不适用于本库。

## F03 完整版本目标、实施依赖与集成检查点（Accepted）
正式开发顺序：CAORS → Granit → Gneiss。每个项目完成当前已确认版本范围的全部必需契约与验收、固定可消费版本后，进入下一项目正式实施；不新增虚假技术依赖。项目内部按实际 DAG 推进；上游缺陷按原契约修复并重新验收、更新 Pin。明确 Future/Optional/Deferred 不自动纳入版本；不得以检查点缩减版本。

- SLC01：当前版本以已确认且纳入版本范围的完整设计为交付目标。
- SLC02：版本范围覆盖全部当前版本契约。
- SLC03：项目顺序固定，项目内按真实能力 DAG 实施。
- SLC04：纵向切片仅作集成检查点。
- SLC05：Demo 不替代正式契约。
- SLC06：禁止破坏最终架构的临时实现。
- SLC07：未实现能力在关联 Issue 或 PR 中跟踪，并标明对版本的影响。
- SLC08：缩减版本范围须用户明确确认。
- SLC09：检查点通过不代表模块或版本完成。
- SLC10：发布须满足全部必需契约及验收。

检查点示例：CAORS consumer；Granit offscreen submit/completion/readback/retirement；Gneiss headless World、拥有型 render packet 到 Granit frame、Asset/Scene/Physics/Editor 集成。Native/Web 按实际声明分别验收。检查点不新增任务 ID，不构成跨项目并行实施授权。
