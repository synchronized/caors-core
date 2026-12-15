<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 架构与原理

本目录维护长期模型、职责和权衡；具体接口见[参考](../reference/README.md)，
接入步骤见[指南](../guides/README.md)，目标契约见[设计](../design/README.md)，发布证据见[版本索引](../versions/README.md)。


- [跨编译模块边界](module-boundary.md)：唯一 runtime、native C++ ABI、跨模块数据、视图、capability 和卸载约束。

重要的新架构取舍可按规范新增 ADR；未建立独立决策前，不为目录结构创建空占位文件。
