<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 路线图

资源、资产及 IO 已退出底座，应用策略由宿主负责，见[退出指南](guides/application-modules-removal.md)。

本页维护后续方向、依赖和阶段摘要，不枚举当前 API，也不维护已完成提交清单。
单项任务的范围与状态由[计划索引](plans/README.md)指向的 Plan 维护，当前能力见
[文档中心](README.md)，稳定性边界见[API 政策](reference/api-stability.md)。

最新版本为 [v0.8.0：底座职责收缩](versions/v0.8.0.md)，
已发布 alpha 源码并完成验收与公开下载复核；详细范围与发布证据由版本页关联。
[v0.3.0：异步 loader 与宿主 I/O 接入](versions/v0.3.0.md)保留其范围及发布证据。
[v0.4.0：统一 VFS 与异步范围读取](versions/v0.4.0.md)保留其范围及发布证据；固定 Linux 性能复验继续由[来源快照计划](plans/provider-snapshot-cost.md)跟踪。
[v0.2.0](versions/v0.2.0.md) 已完成实现验收，公开发布状态由其版本页维护，既有延期复验继续由原计划跟踪。
[v0.5.0：资源显式刷新与分块读取](versions/v0.5.0.md)保留其范围、发布证据与固定 Linux 性能复验延期。
CAORS 独立 Web 平台已交付；Gneiss 联调继续由关联计划跟踪，不计为已验收。
以下其他候选方向尚不构成承诺排期，启动时再明确范围和验收。
原有逐 API 完成清单归档到[整理前基线](records/history/2026-10-19-roadmap-baseline.md)。

## Foundation 重构主线

下一目标为 [v0.9.0](versions/v0.9.0.md)，以附件 v0.12 目标设计为依据。
[开发计划](plans/foundation-redesign.md)维护 M00–M09 依赖与状态。审计、原型及各模块集成之后，M08 交付 [Platform MVP](plans/foundation-redesign.md#m08-platform-mvp) 并完成跨平台验收。Gneiss 在 v0.9.0 发布后接入。
基线审计已交付，当前批次由开发计划维护。当前 API 继续以 [Reference](reference/README.md) 为准。

原有 Math 快路径、对象图、分配器等候选方向需要在 M00 逐项对照，不能直接沿用为并行架构承诺。
已有计划和测试保留历史证据，是否复用、替代或延期由活动计划审计决定。

## 6. 应用策略边界

资源、资产及文件服务由下游实现，不继续维护内建资源系统或动态加载依赖图。
变更及迁移见[退出指南](guides/application-modules-removal.md)。

## 7. 任务调度

统一 context、轻量 executor 和协程请求等待已有迁移验收；内置后端已[移除 Asio](plans/standard-thread-backends.md)，延期扩展验证见
[Tasks 计划](plans/asio-task-redesign.md)。当前 API 见[tasks](reference/tasks.md)。
后续 Execution/Async/Jobs 的任务和边界统一由 [Foundation 计划](plans/foundation-redesign.md)维护；旧候选不构成额外排期。

## 8. 事件与委托

当前同步模型见[events](reference/events.md)。跨线程事件队列和异步投递需另行明确所有权、线程与调度边界，
不把现有单线程约束隐式扩展为线程安全保证。
