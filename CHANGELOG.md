<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 新增 [后台计算](docs/reference/tasks.md#后台计算)组件 `caors::background` 和 `caors::background_async`，支持有界投递、轮询、协程等待及独立 Web Worker 构建。Native 和 Web Worker 均支持预分配输出与第三方分配的独占结果。

- 新增 `scripts/cache.cmake`，可直接查看依赖缓存、预览清理并按需执行，无需指定构建目录。
