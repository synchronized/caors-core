<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P12 浮点存档与标签补丁

## 两种存档格式的实际表现

独立消费工程使用正式安装包。对原生 `float` 和 `double` 分别编译采集与恢复计划，把 1.25、正零、负零、带指定附加位的 NaN、正无穷和负无穷依次采集为逻辑值，再分别经过自描述 JSON 和 MessagePack 写入、读取并恢复为同宽原生类型。两种格式的 24 条路径均保留逻辑值及其哈希。同值的 f32 与 f64 仍不相等。[实验提交 3adc4537](https://github.com/synchronized/caors-core/tree/3adc4537/tests/prototypes/greenfield-p12)

| 输入位模式 | JSON 读回 | MessagePack 读回 |
| --- | --- | --- |
| f32 `0x7fc00042` | `0x7fc00000` | `0x7fc00042` |
| f64 `0x7ff8000000000042` | `0x7ff8000000000000` | `0x7ff8000000000042` |
| f32/f64 负零 | 保留负号位 | 保留负号位 |

JSON 的 NaN 标记在读回时产生规范 NaN。三个目标的样本支持以种类和逻辑值作为跨格式验收条件。位模式是本次观察，跨格式契约仍按 [V-S06](../plans/greenfield/meta-serialization.md) 执行。

## 标签补丁

在 `transform` 全局 GUID 分支的必需载荷中，把 `position.x` 从 f32 的 1 替换为 10。原值仍为 1，新值通过 Schema 校验，Diff 重放得到同一结果。将相同补丁用于载荷相同的 `pose` 分支，在第 0 个操作、第 0 个路径段报告标签失配。两步补丁在第 2 步访问不存在的字段时整体失败。更换标签时 Diff 整体替换根分支，用记录删除操作移除标签的必需载荷也被拒绝。

生产补丁的基线已有替换、增删与移动。[PR #73](https://github.com/synchronized/caors-core/pull/73) 补齐设计中的 `test_value`。它校验本批当前值，失配时保留原根与错误位置。成功的校验可与可撤销修改混用。[Linux 常规检查](https://github.com/synchronized/caors-core/actions/runs/47674374298) · [Web 常规检查](https://github.com/synchronized/caors-core/actions/runs/47674374584)

## 复现与范围

从实验提交配置 `tests/prototypes/greenfield-p12`。将 `CMAKE_PREFIX_PATH` 指向 CAORS 安装前缀，构建后运行 `ctest -V`。Windows MSVC 19.41 x64 共享 Release 使用合并演练 `bfc0be42` 的安装包；Web wasm32 单线程 Release 使用 `91da8c59` 的静态包、Emscripten 5.0.6 和 Node 24。Linux x64（GCC 13.3）从实验分支构建并安装共享库，再运行同一消费程序。三个目标得到表中相同结果。[Linux 安装消费](https://github.com/synchronized/caors-core/actions/runs/47674698811)

[PR #74](https://github.com/synchronized/caors-core/pull/74) 将已确定的映射键规则接入逻辑值、离线 Schema 和原生存档计划。自描述 JSON 与 MessagePack 拒绝含布尔键的输入。布尔字段和映射条目值继续读写。枚举键在原生计划中仍按其文本表示编码。[Linux](https://github.com/synchronized/caors-core/actions/runs/47675372912) · [Windows](https://github.com/synchronized/caors-core/actions/runs/47675372327) · [Web](https://github.com/synchronized/caors-core/actions/runs/47675372246)

深度实验在 Windows 上使用集成安装包 `9eb31961`，在 Web 上沿用上述静态包。Linux GCC 13.3 重新构建安装包后也通过了该实验。[Linux 深度验证](https://github.com/synchronized/caors-core/actions/runs/47676496419)

按格式的默认 64 层上限构建两棵嵌套记录，只修改最深处的 f32 叶值。Diff 得到一条经过 63 层字段的替换操作，重放得到目标树。两种格式在深度额度为 64 时写入成功，降到 63 时均拒绝。释放两棵树、补丁与临时结果后，默认标签的存活字节回到基线，分配与释放次数配对。[深度实验 9b4ad3ac](https://github.com/synchronized/caors-core/tree/9b4ad3ac/tests/prototypes/greenfield-p12)

本次覆盖 V-D04、V-D05 和 V-S06 的上述链路，以及默认格式深度内的释放。现行 `diff(before, after)` 未提供计算预算。超出预算后的返回契约见[已确认契约](../plans/greenfield-architecture.md#基础模块已确认契约)。本次原型之后，需在正式入口复验预算恰好用完、超限与重试。此项仍阻塞 P12 的预算验收。
