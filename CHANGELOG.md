<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 待发布变更

本页只列尚未发布的用户可见变化。已发布版本的兼容性提示、升级步骤和附件见 [GitHub Releases](https://github.com/synchronized/caors-core/releases)。

## Unreleased

- 后台计算服务支持复用后端配置和模块描述。Web 调用方将 `web_worker` 构造方式改为 `service{web_backend{}, transforms::module, budget}`，脚本子目录由 `worker_directory` 指定。Native 手写操作表入口保留。请重新生成模块头并配套部署 Worker，详见[后台计算](docs/reference/tasks.md#共用-native-和-web-操作声明)。
