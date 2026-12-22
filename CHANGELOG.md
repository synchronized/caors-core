<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 源码构建默认使用 caors-build v0.2.2，支持导出依赖归档清单和离线核验。父工程预加载版本须满足 `>= 0.2.2 且 < 0.3.0`。锁定 Catch2 源码时需在声明中指定 `CACHE_NAME catch2`。
