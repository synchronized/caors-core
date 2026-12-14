<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors 开发计划 · v0.264

本目录跟踪剩余工作、依赖与验收边界。v0.264 是导入的规划文档版本，工程版本由仓库单独维护。
目标行为见[目标设计](../../design/README.md)，已发布范围见[版本索引](../../versions/README.md)。

先读[仓库基线](../../records/history/caors-design-baseline.md)与[执行权限](governance.md)。

[M0 基线审计](../../records/2026-12-14-foundation-baseline.md)记录首批证据。[首批接口迁移与验证](../../records/2026-12-14-foundation-contracts.md)列出变更及未覆盖配置。
全局任务表中的源码观察保留导入时的基线，继续实施前对照当前 HEAD 复核。

## 按领域查任务

| 工作范围 | 全局任务表 |
| --- | --- |
| 基线与底层能力 | [基线](implementation-plan.md#m0-baseline) · [平台](implementation-plan.md#m1-platform) · [内存](implementation-plan.md#m2-memory) · [Core](implementation-plan.md#m3-core) |
| 执行与数据 | [异步](implementation-plan.md#m4-async) · [Jobs](implementation-plan.md#m5-jobs) · [数据](implementation-plan.md#m6-data) |
| 诊断与计算 | [日志](implementation-plan.md#m7-logger) · [追踪](implementation-plan.md#m8-trace) · [数学](implementation-plan.md#m9-math) |
| 交付 | [下游接入](implementation-plan.md#m10-consumers) · [发布](implementation-plan.md#m11-release) |

## 从哪里继续

1. 在实际工作树核对当前分支、HEAD、未提交差异、适用 AGENTS 与构建入口。以 [CAORS-000](implementation-plan.md#m0-baseline) 只读审计开始，保留可复核证据。
2. 按[任务依赖图](implementation-plan.md#n90-a-完整实施任务-dag)中的 Hard Dependency 选择后续任务。先确认现有实现与缺口，再在授权范围内修改。按[目标契约索引](../../design/README.md)定位行为。
3. 涉及 Jobs 时结合[专项复验](jobs-implementation-plan.md)与 [v0.12.0 验收记录](../../records/2026-12-13-v0-12-0-acceptance.md)。已有证据可复用的部分免于重复工作，缺少的断言和配置仍要补齐。
4. 按[交接规则](delivery.md)核对实际消费者与发布门禁。[历史审计](../../records/history/caors-design-audit.md)只提供查找线索。

例如查 CAI24，先在全局计划找到 CAORS-090 → 105，再对照 [Jobs 接入](../../design/jobs-integration.md)与[异步状态](../../design/async.md)。提交失败须回滚预留，观察者取消后仍要等真实清理才归还 Scope activity。两项共用实现，验收分别记录。
