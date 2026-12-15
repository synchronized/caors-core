<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 文档中心

文档按实际职责存放，规范见[项目文档规范](../DOCUMENTATION_GUIDE.md)。
当前 API、实施计划和历史证据分别维护，计划中的能力不代表已经可用。

## 推荐阅读顺序

- 初次接入：[构建安装](guides/build.md) → [运行示例](../examples/README.md) →
  [模块参考](reference/README.md) → [稳定性政策](reference/api-stability.md)。
- 从 v0.12.0 迁移到 v0.13.0请参阅[v0.12.0 升级指南](guides/upgrade-from-v0-12.md)。
- 升级现有游戏或插件可查阅[v0.10.0 至 v0.11 的 Jobs 升级指南](guides/upgrade-v0-11.md)或[v0.9.0 至 v0.10 的迁移对照](guides/upgrade-v0-10.md)。
- 参与开发：[开发规范](guides/development.md) → [文档规范](../DOCUMENTATION_GUIDE.md) →
  [路线图](roadmap.md) → [相关计划](plans/README.md) → [测试组织](../tests/README.md)。

[基础库研究与负载复核](../benchmarks/results/2026-12-15-foundation-research.md)汇总作业、数据、诊断和数学的测量与决策。

## 模块范围调整

[作业扩展复验](records/2026-12-15-jobs-verification.md)汇总五阶段的 25 项验证。

[分批集成验证](records/2026-12-15-foundation-integration.md)记录各次受测提交与主线合并的对应关系。
[基础库主线验收](records/2026-12-15-foundation-acceptance.md)汇总平台、独立消费者、离线交付与未覆盖范围。
[公共 API 复核](records/2026-12-15-public-api-review.md)记录日志调用、候选名称和仍需明确的接口边界。

[异步字节预算](reference/tasks.md#异步字节预算)与[本地验收记录](records/2026-12-14-buffer-budget.md)涵盖等待、取消及凭证移交。

不可变值树、Path 和 Patch 的公共入口见 [Data 参考](reference/data.md)。

游戏日志的接入、容量配置、宿主消费和任务追踪见 [Diagnostics 参考](reference/diagnostics.md)。

编译目标、页大小、处理器亲和性和指令集查询见 [Platform 参考](reference/platform.md)。

资源、资产和 IO 已退出底座；接入与破坏性变化见[退出指南](guides/application-modules-removal.md)。
原宿主资源加载计划已停止，历史版本的资源和文件能力不代表当前工作树仍提供这些接口。

## 后续规划

- 查目标行为和模块边界，从[目标设计](design/README.md)按领域进入。
- 选择下一项工作，从[基础库实施计划](plans/caors/README.md)核对依赖和验收要求。其他待办与延期复验见[计划索引](plans/README.md)。
- 查已交付的能力，先看[当前参考](reference/README.md)，再按版本查[验收记录](records/README.md)。

## 早期架构与实施记录

[v0.10 模块核对记录](records/2026-12-08-v010-module-audit.md)汇总公开入口、安装组件及边界调整的验证结果。

架构调整版本的交付范围见 [v0.10.0 完整架构调整](versions/v0.10.0.md)，模块设计与架构决策见[设计索引](plans/greenfield/README.md)，实施顺序与验收见[开发计划](plans/greenfield-architecture.md)，首批运行结果见 [P00 组件消费](records/2026-12-06-greenfield-p00.md)、[P01 内存自举](records/2026-12-06-greenfield-p01.md)、[P02 嵌套容器传播](records/2026-12-06-greenfield-p02.md)、[P03 跨模块类型身份](records/2026-12-06-greenfield-p03.md)、[P04 插件卸载](records/2026-12-06-greenfield-p04.md)和 [P05-A 续体预约](records/2026-12-06-greenfield-p05.md)。基础模块迁移的验证见 [P11 虚拟内存部分失败](records/2026-12-06-greenfield-p11.md)、[P13 槽位句柄与内存池](records/2026-12-06-greenfield-p13.md)、[P14 对象所有权与缓冲冻结](records/2026-12-07-greenfield-p14.md)和 [P19 名称驻留与 GUID](records/2026-12-07-greenfield-p19.md)。数据与存档链路见 [P12 浮点存档与标签补丁](records/2026-12-07-greenfield-p12.md)，共同构建与游戏侧消费见[基础模块集成验证](records/2026-12-07-foundation-integration.md)。

Math 的仓内实现与本机验证已完成，范围和结果见 [Math 仓内验收](records/2026-12-05-foundation-math.md)。
跨 DLL 内存、Arena、并发预算和不可变值往返的运行结果见 [Base 与 Core 专项验收](records/2026-12-05-foundation-base-core-value.md)。
执行器的队列重试与关闭后续体投递见[手动执行器首次验收](records/2026-12-05-manual-executor.md)。
多 worker 并发与退出顺序见[有界线程池验收](records/2026-12-05-execution-thread-pool.md)。
游戏 CPU 工作的依赖、协程等待及关闭顺序见 [Jobs 参考](reference/jobs.md) 和 [M07 验收](records/2026-12-05-async-jobs.md)。
各模块原型的失败路径、跨 DLL 边界与本机复验范围见 [M08 验收记录](records/2026-12-05-foundation-m08.md)。
共用执行器时的顺序与分层许可见[串行执行器验收](records/2026-12-05-serial-executor.md)。

[v0.9.0 Foundation 重构](versions/v0.9.0.md)已完成 M00–M08，实施证据见[M08 记录](records/2026-12-05-foundation-m08.md)；先读[开发计划](plans/foundation-redesign.md)，目标契约见[设计索引](plans/foundation/README.md)。
按旧 API 查找仓内消费者和迁移条件，见[M00 逐声明审计](records/foundation-m00-api.md)。

## 当前版本

[v0.13.0 基础库契约与诊断](versions/v0.13.0.md)已发布 alpha 源码，见[验收记录](records/2026-12-15-v0-13-0-acceptance.md)。

上一版 [v0.12.0 Jobs 扩展](versions/v0.12.0.md)，源码及公开复核证据见[验收记录](records/2026-12-13-v0-12-0-acceptance.md)。

上一版 [v0.11.0 Jobs 基础驱动](versions/v0.11.0.md)，alpha 源码和公开下载复核已完成，详细证据见[发布记录](records/2026-12-12-v0-11-0-acceptance.md)。

上一发布 [v0.7.0：Emscripten 单线程平台接入](versions/v0.7.0.md)的 CAORS 平台集成已完成，已发布独立平台 alpha 源码，Gneiss 联调延期；构建与调度见 [Web 指南](guides/emscripten.md)，验收进展见[集成记录](records/2026-10-20-emscripten-integration.md)。

依赖的首次获取、离线和恢复见[第三方依赖指南](guides/third-party-dependencies.md)。

历史版本 [v0.6.0：依赖源码缓存与构建诊断治理](versions/v0.6.0.md)已发布 alpha 源码，最终验收与公开下载复核通过。

历史版本 [v0.5.0：资源显式刷新与分块读取](versions/v0.5.0.md)已发布 alpha 源码并完成最终验收与公开下载复核；固定 Linux 性能复验延期，设计见关联开发计划。

[v0.4.0：统一 VFS 与异步范围读取](versions/v0.4.0.md)已发布 alpha 源码并完成最终验收与公开下载复核；设计与范围见[实施计划](plans/asynchronous-vfs.md)。
原宿主原生 I/O 接入仅保留历史入口，当前迁移见[退出指南](guides/application-modules-removal.md)。

上一版本为 [v0.3.0：异步 loader 与宿主 I/O 接入](versions/v0.3.0.md)，已发布 alpha 源码并完成公开下载复核；
具体设计见[异步资源 loader 计划](plans/asynchronous-resource-loader.md)，实际 API 与验收状态分别由参考及执行记录维护。
[v0.2.0](versions/v0.2.0.md) 的实现验收与发布状态继续由其版本页维护。

## 分类入口

| 目录 | 主要问题 | 入口 |
| --- | --- | --- |
| guides | 如何构建、接入、注册、测量和参与开发 | [操作与开发指南](guides/README.md) |
| reference | 当前 API、格式、配置与行为契约 | [模块与政策参考](reference/README.md) |
| concepts | runtime、模块协作和 ABI 原理 | [架构与原理](concepts/README.md) |
| checklists | 如何重复执行检查，哪些条件必须满足 | [验收清单](checklists/README.md) |
| design | 未来模块需要满足哪些契约 | [目标设计](design/README.md) |
| plans | 下一步做什么、怎样实施和验收 | [计划索引](plans/README.md) |
| records | 实际执行、审计与历史证据 | [记录索引](records/README.md)、[原生记录与不可变值链路](records/2026-12-01-foundation-value-serialization.md) |
| versions | 单次版本的固定范围、依赖与出口 | [版本规划](versions/README.md) |
| templates | 创建版本与验收文档需要哪些字段 | [文档模板](templates/README.md) |

全局方向见[路线图](roadmap.md)；可运行程序见[示例目录](../examples/README.md)，
行为测试见[测试目录](../tests/README.md)，测量数据见[性能结果](../benchmarks/results/README.md)。
分类目录 README 管理具体条目，本页不再重复完整清单。

用户可见变化见[CHANGELOG](../CHANGELOG.md)，维护者发布步骤见[发布流程](guides/release.md)。
