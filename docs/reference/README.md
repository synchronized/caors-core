<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# API 与行为参考

本目录说明当前实现的接口、格式、所有权、生命周期、线程和失败契约。
操作步骤见[指南](../guides/README.md)，设计边界见[概念](../concepts/README.md)，
未来方向见[路线图](../roadmap.md)。

## 基础设施

- [Platform](platform.md) 介绍编译目标、环境变量、系统页大小、可用逻辑处理器与基础指令集查询。

- [Core](core.md) 介绍 string_name、GUID 和基础容器。
- [编译期配置](config.md)：异常检测、内部分配策略和默认 new 对齐。
- [统一错误](error.md)：Base 状态、模块错误分类、result 和 std::error_code 适配。
- [内存系统](memory.md)：resource、allocator、策略、调试与线程约束。
- [数学类型](math.md)：值类型、变换、投影、几何及 Meta/序列化适配。
- [Traits 与适配](traits.md)：扩展点、adapters 边界和特化规则。

## 类型、对象与数据

- [Data](data.md) 介绍不可变值、稳定身份序列、路径和补丁。

- [类型名称与身份](identity.md) 区分运行期标识和持久身份。
- [Meta](meta/README.md)：类型身份、registry、metadata 和 capability。
- [属性](meta/property.md)与[方法](meta/method.md)说明字段读写和重载选择。
- [Meta 值与运行期视图](meta/value.md)：any、any_ref、value_ref、argument 和能力视图。
- [对象系统](objects.md)：宿主所有权与持久引用。
- [序列化](serialization/README.md)：schema、codec、JSON/MessagePack、配置与 resolver。

## 执行与事件

- [Execution 与 Async](tasks.md)：有界执行器、[Native 后台计算](tasks.md#native-后台计算)、定时任务、协程所有权、取消与共享完成通知。
- [Jobs 静态任务图](jobs.md)：依赖、有限调度、固定分块归约及协程观察。
- [Diagnostics 日志与追踪](diagnostics.md)：日志缓冲、宿主消费、任务计时、嵌套作用域与累计计数。
- [Events](events.md)：delegate、signal、sink、连接和同步 dispatcher。

## 兼容政策

- [API 稳定性](api-stability.md)：当前阶段、稳定候选与实验性范围；Beta Gate 另由执行清单维护。
