<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 第三方依赖入口

本目录维护 CAORS 自有的依赖目标组装，不提交第三方源码副本。
获取、离线、并发锁、恢复及许可证规则见[第三方依赖指南](../docs/guides/third-party-dependencies.md)。
默认身份、版本范围与摘要由[依赖清单](../cmake/caors_dependency_catalog.cmake)维护，缓存实现为
[独立 caors-build 模块](https://github.com/synchronized/caors-build/blob/v0.3.0/cmake/caors_dependency_cache.cmake)。

cache 为可重新填充的本地目录，已由 .gitignore 排除；不得提交缓存或把编译产物放入其中。
在仓库根目录运行 `cmake -P scripts/cache.cmake` 查看用量，清理步骤见[缓存维护](../docs/guides/third-party-dependencies.md#缓存维护)。
