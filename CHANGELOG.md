<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 后台计算模块使用 `compute_module` 声明，自动生成握手清单，按模块类型校验绑定表和具名提交。操作编号按列表顺序分配，移除 `operation_id` 的版本字段，Native 手写操作表仍可使用。CMake 构建函数移除操作清单参数，Web 通过 `caors_install_compute_module` 部署带内容哈希的 Worker。宿主和模块需配套重编，详见[后台计算](docs/reference/tasks.md#共用-native-和-web-操作声明)。
