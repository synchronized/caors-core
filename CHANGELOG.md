<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 使用默认分配器的基础容器可直接传入资源引用或指针。若参数也能作为元素值，请用 `caors::allocator{resource}` 明确选择分配器，详见[基础容器适配](docs/reference/memory.md#基础容器适配)。
