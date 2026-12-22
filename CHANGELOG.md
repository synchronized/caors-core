<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 使用默认分配器的基础容器可直接传入资源引用或指针。若参数也能作为元素值，请用 `caors::allocator{resource}` 明确选择分配器，详见[基础容器适配](docs/reference/memory.md#基础容器适配)。

- 源码构建默认使用 caors-build v0.2.0。预加载工具的父工程需使用 0.2.x，离线构建需准备对应归档或安装包。
  IDE 目标目录支持父工程前缀，CTest 支持按项目、模块、类型和风险筛选，保留短标签。
