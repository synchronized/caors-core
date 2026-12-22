<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 源码构建默认使用 caors-build v0.2.2，支持导出依赖归档清单和离线核验。父工程仍可预加载 0.2.0 和 0.2.1。使用 v0.2.2 锁定 Catch2 源码时需在声明中指定 `CACHE_NAME catch2`。
