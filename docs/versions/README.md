<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 版本与验收

本目录维护某次版本的固定范围、关联任务依赖、交付形式与发布出口，并保存各版本的实际验收证据。
当前工程版本由[caors_version.cmake](../../cmake/caors_version.cmake)维护，用户可见变化见
[CHANGELOG](../../CHANGELOG.md)，状态和兼容承诺见[API 政策](../reference/api-stability.md)。

## 交付历史

版本页保留当时的范围和术语。历史计划与专项记录链接固定到整理前的 Git 提交。

| 版本与范围 | 验收证据 | 交付状态 |
| --- | --- | --- |
| [v0.16.0 Meta 成员查询与读写访问](v0.16.0.md) | [验收](v0.16.0-acceptance.md) | 候选验收中 |
| [v0.15.0 构建工具与父子工程依赖管理](v0.15.0.md) | [验收](v0.15.0-acceptance.md) | 已发布 |
| [v0.14.0 类型身份与 Meta 登记](v0.14.0.md) | [验收](v0.14.0-acceptance.md) | 已发布 |
| [v0.13.0 基础库契约与诊断](v0.13.0.md) | [验收](v0.13.0-acceptance.md) | 已发布 |
| [v0.12.0 Jobs 扩展](v0.12.0.md) | [验收](v0.12.0-acceptance.md) | 已发布 |
| [v0.11.0 Jobs 基础驱动](v0.11.0.md) | [验收](v0.11.0-acceptance.md) | 已发布 |
| [v0.10.0 完整架构调整](v0.10.0.md) | [验收](v0.10.0-acceptance.md) | 已发布 |
| [v0.9.0：Foundation 模块重构](v0.9.0.md) | [验收](v0.9.0-acceptance.md) | 已发布，M09 由下游验证 |
| [v0.8.0：底座职责收缩](v0.8.0.md) | [验收](v0.8.0-acceptance.md) | 已发布 |
| [v0.7.0：Emscripten 单线程平台接入](v0.7.0.md) | [验收](v0.7.0-acceptance.md) | 已发布，Gneiss 联调待验证 |
| [v0.6.0：依赖源码缓存与构建诊断治理](v0.6.0.md) | [验收](v0.6.0-acceptance.md) | 已发布 |
| [v0.5.0：资源显式刷新与分块读取](v0.5.0.md) | [验收](v0.5.0-acceptance.md) | 已发布，固定 Linux 性能复验曾延期 |
| [v0.4.0：统一 VFS 与异步范围读取](v0.4.0.md) | [验收](v0.4.0-acceptance.md) | 已发布 |
| [v0.3.0：异步 loader 与宿主 I/O 接入](v0.3.0.md) | [验收](v0.3.0-acceptance.md) | 已发布 |
| [v0.2.0：宿主集成与生命周期契约](v0.2.0.md) | [验收](v0.2.0-acceptance.md) | 未公开发布 |

后续版本从[版本模板](../templates/version-plan.md)建立，不将规划号写成已发布工程版本。

## 状态与收口

- 规划中：确定范围、非目标、任务依赖、平台和发布阻塞项。
- 实施中：跟踪 Issue 或 PR 的验收条件，不在版本页维护第二份任务明细。
- 待验收：范围已实现，发布清单仍有需要核实的项。
- 候选已验收，尚未发布：版本准备完成；最终 main SHA 与制品仍按发布流程固定、核实。
- 已发布：有实际 tag/Release、公开交付和复核证据，版本页保留最终范围与链接。
- 取消或被取代：注明原因和替代者，不把未发布范围记为完成交付。

验收条件见[发布清单](../checklists/release-readiness.md)，执行顺序见[发布流程](../guides/release.md)，
实际结果见各版本的验收文件。
