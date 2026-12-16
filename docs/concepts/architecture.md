<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 模块职责与依赖

## 怎样选择组件

| 需求 | 组件与职责 |
| --- | --- |
| 分配与组织数据 | [Memory](../reference/memory.md) 提供资源和分配器，Containers 在其上提供容器。Identity 与 Containers 支撑 [Core](../reference/core.md)。 |
| 描述类型与数据 | [Meta](../reference/meta/README.md) 查询 C++ 对象，[Data](../reference/data.md) 表达独立于原生地址的不可变值。 |
| 读写配置与存档 | [Serialization](../reference/serialization/README.md) 分离契约、格式和原生计划。离线工具可只链接格式或契约组件。 |
| 调度工作 | [Execution 与 Async](../reference/tasks.md) 提供执行和协程，[Jobs](../reference/jobs.md) 处理作业图。两者都建立在 Execution 上。 |
| 组合多个模块 | 使用 integration 目录的组合目标，如 `events_async`、`async_jobs`、`math_serialization`。数学适配的 GLM 依赖随相关目标传播。 |

CMake 组件表示消费端可以选择的依赖集合。实际库与导出以[构建目标](../../src/CMakeLists.txt)为准。
宿主与插件交换 CAORS 对象时须共享同一个运行库实例，详见[模块边界](module-boundary.md)。

## 宿主需要负责什么

宿主选择资产标识、文件与网络后端、加载顺序、缓存、取消和热重载策略。宿主读取完整文本或字节后交给 JSON 或 MessagePack，编码后自行保存。存档对象的稳定身份由宿主映射到本次运行中的实例。

宿主还需要定义插件入口和服务表，管理动态库的装载顺序。停止接纳新工作后，排空已接纳工作、释放借用和依赖插件代码的对象，再卸载动态库。见[插件接入](../guides/plugin-integration.md)。
