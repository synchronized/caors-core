<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 示例

保留 memory、math、meta、object、serialization、execution 和 version 示例。
资源、资产及 IO 专用 alpha/beta 示例随模块删除，不提供兼容装配。

构建方式见[构建指南](../docs/guides/build.md)，迁移见[退出指南](../docs/guides/application-modules-removal.md)。

[场景宿主](serialization/scene/host.cpp)由游戏模块登记玩家，在作业中迁移旧分数、反射编辑并重读新存档。协程收到作业终态后宿主排空并释放注册代。共享构建会加载并卸载示例插件，静态构建把同一模块编入宿主。测试构建可运行：

```sh
cmake --build <构建目录> --config Release --target caors_scene_host
ctest --test-dir <构建目录> -C Release -R caors.integration.scene_host --output-on-failure
```
