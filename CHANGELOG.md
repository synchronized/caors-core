<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 从源码构建时，CMake 对 MSVC 检查协程帧异常释放，对 GCC 检查协程首次恢复。检测到缺陷时停止配置，工具集选择见[构建指南](docs/guides/build.md#环境要求)。
