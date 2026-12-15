<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 路线图

资源、资产及 IO 已退出底座，应用策略由宿主负责，见[退出指南](guides/application-modules-removal.md)。

本页维护后续方向、依赖和阶段摘要，不枚举当前 API，也不维护已完成提交清单。
单项任务的范围与状态由[计划索引](plans/README.md)指向的 Plan 维护，当前能力见
[文档中心](README.md)，稳定性边界见[API 政策](reference/api-stability.md)。

基础库已完成本轮[实现与验收](records/2026-12-15-foundation-acceptance.md)。后续按[活动计划](plans/caors/implementation-plan.md)核对交接及发布条件。
[目标设计](design/README.md)记录契约，新增需求沿用[交接规则](plans/caors/delivery.md)。
目标设计中的候选接口与任务顺序不代表版本排期。

最新版本为 [v0.13.0 基础库契约与诊断](versions/v0.13.0.md)。
上一版 [v0.12.0 Jobs 扩展](versions/v0.12.0.md)，阶段 B–F 已完成源码发布与集中验收。

上一版 [v0.11.0 Jobs 基础驱动](versions/v0.11.0.md)，
已发布 alpha 源码并完成验收与公开下载复核；详细范围与发布证据由版本页关联。
[v0.3.0：异步 loader 与宿主 I/O 接入](versions/v0.3.0.md)保留其范围及发布证据。
[v0.4.0：统一 VFS 与异步范围读取](versions/v0.4.0.md)保留其范围及发布证据；固定 Linux 性能复验继续由[来源快照计划](plans/provider-snapshot-cost.md)跟踪。
[v0.2.0](versions/v0.2.0.md) 已完成实现验收，公开发布状态由其版本页维护，既有延期复验继续由原计划跟踪。
[v0.5.0：资源显式刷新与分块读取](versions/v0.5.0.md)保留其范围、发布证据与固定 Linux 性能复验延期。
CAORS 独立 Web 平台已交付；Gneiss 联调继续由关联计划跟踪，不计为已验收。
以下其他候选方向尚不构成承诺排期，启动时再明确范围和验收。
原有逐 API 完成清单归档到[整理前基线](records/history/2026-10-19-roadmap-baseline.md)。

## Foundation 重构主线

[v0.10.0 完整架构调整](versions/v0.10.0.md) 已完成模块迁移、整版验收与源码发布。[验收记录](records/2026-12-08-v0-10-0-acceptance.md)

M00–M08 已随 [v0.9.0](versions/v0.9.0.md) 发布，包含 Platform MVP。M09 由 Gneiss 在实际接入时验证场景读入、异步资源、Jobs 更新和世界销毁。任务边界与前置条件见[开发计划](plans/foundation-redesign.md)。

原有 Math 快路径、对象图、分配器等候选方向的历史核对见 [M00 审计](records/foundation-m00-api.md)。
已有计划和测试保留历史证据，是否复用、替代或延期由活动计划审计决定。

## 6. 应用策略边界

资源、资产及文件服务由下游实现，不继续维护内建资源系统或动态加载依赖图。
变更及迁移见[退出指南](guides/application-modules-removal.md)。

## 7. 任务调度

统一 context、轻量 executor 和协程请求等待已有迁移验收；内置后端已[移除 Asio](plans/standard-thread-backends.md)，延期扩展验证见
[Tasks 计划](plans/asio-task-redesign.md)。当前 API 见[tasks](reference/tasks.md)。
Jobs 的[原版计划](plans/jobs/caors-jobs-implementation-plan-v0.41.md)保留阶段划分。
[作业图目标设计](design/jobs.md)对应的阶段 B–F 结果见[专项复验](records/2026-12-15-jobs-verification.md)。

## 8. 事件与委托

当前同步模型见[events](reference/events.md)。跨线程事件队列和异步投递需另行明确所有权、线程与调度边界，
不把现有单线程约束隐式扩展为线程安全保证。
