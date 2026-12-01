<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Foundation 首条原生记录与不可变值链路

本批在 `feature/foundation-redesign` 实现显式记录授权、冻结注册代、可达字段的采集计划，以及 `caors.value` v1 自描述 JSON 双向转换。接口与用法见[原生记录采集](../reference/serialization.md#从原生记录采集不可变值)。

## 本机证据

Windows x64，`windows-msvc-debug`。通过 `scripts/msvc.ps1 -Action configure` 初始化 MSVC，随后以 5 个并行作业编译和链接 Runtime 及以下 13 个目标，最终构建退出码为 0。

| 范围 | 目标 |
| --- | --- |
| 记录采集、JSON 读写、旧序列化 | `caors_serialization_value_test`、`caors_serialization_core_test` |
| Core 存储与值树 | `caors_core_foundation_storage_test`、`caors_core_value_test` |
| 事件与任务 | `caors_events_core_test`、`caors_tasks_task_test`、`caors_tasks_execution_context_test`、`caors_tasks_thread_pool_test`、`caors_tasks_executor_test`、`caors_tasks_request_test`、`caors_tasks_coroutine_test` |
| 动态库消费者 | `caors_pmr_boundary_test`、`caors_callback_lifetime_test` |

编译暴露了旧 MessagePack 无效 UTF-8 夹具对字节缓冲头部插入的依赖，夹具现按实际字节顺序追加。新夹具覆盖同代和跨代输入、嵌套成员与按值 getter、十三类值、保留名称、重复字段、严格数值、预算和错误字节位置。

## 待验范围

按本阶段约定只编译、链接。运行时往返、跨 DLL 生命周期与分配释放的断言尚待执行，P06/P07 和版本验收仍需运行证据。下一批继续原生构造与恢复。平台矩阵、实际 Gneiss 迁移和版本发布门槛见[活动计划](../plans/foundation-redesign.md)。
