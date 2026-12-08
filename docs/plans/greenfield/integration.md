---
document_id: caors.greenfield.integration-design
version: "0.07"
design_status: candidate
implementation_status: in_progress
validation_status: partially_validated
updated: 2026-12-07
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Integration 详细设计

每个适配器独立头、命名空间、target facade；不得被底层模块反向引用。依赖以下为候选精确上限，实际直接 include 必须逐项验证；如需额外 Base 等直接依赖先更新白名单。

| 适配器 | 直接依赖 | 契约 |
|---|---|---|
| math_identity | Math, Identity | 统一 traits 声明头，实例化前一致可见 |
| math_meta | Math, Meta, Identity | 显式注册数学描述，不静态注册 |
| math_serialization | math_identity、Meta、Serialization Native | 复用数学字段注册，登记存档元数据，按逻辑分量编码 |
| async_jobs | Async, Jobs | job 完成桥接唯一终态；取消请求不等于图终止；持有图凭证至完成 |
| events_execution | Events, Execution | 拥有式 payload 投递；拒绝归还或显式失败；断开后在途工作寿命明确 |
| events_async | Events, Async | 单次等待订阅；完成/取消竞争唯一终态，注销在途回调 |
| execution_diagnostics | Execution, Diagnostics | 在执行线程交付完整工作项区间，静止期配置观察器 |
| memory_diagnostics | Memory, Diagnostics | 独立缓冲，静止安装/卸载，重入丢弃 |
| memory_containers | Memory, Containers | 调用方资源拥有式快照，容量变化有界重试 |

适配器之间默认不互依赖。math_meta 若需 math_identity 的特化头，应显式允许该单向适配器边；本版选择允许 math_meta→math_identity、math_serialization→math_identity（后者仅当需要身份），不得重复定义 traits。宿主负责安装与关闭顺序，适配器不建立全局服务。验收 V-G01 单适配器独立消费；V-G02 拒绝、取消、注销、代码寿命；V-G03 数学分量与 traits ODR；V-G04 观测递归与快照一致性。数学反射的独立安装消费、数学字段和存档恢复已在本地复验，见[数学反射与存档恢复](../../records/2026-12-07-foundation-integration.md#数学反射与存档恢复)。游戏还可[独立请求数学存档适配](../../records/2026-12-07-foundation-integration.md#游戏独立消费数学存档适配)。Events 到 Execution 的订阅转发、拒绝重试和断开后的在途工作已完成[本地复验](../../records/2026-12-07-foundation-integration.md#跨执行器事件订阅)。Events 与 Async 的单次等待、取消和订阅回收见[验收记录](../../records/2026-12-07-foundation-integration.md#协程单次等待事件)。Memory 与 Containers 的存活分配快照、有限重试和输出资源验证见[快照记录](../../records/2026-12-07-foundation-integration.md#存活分配快照与重试)。Jobs 调度与协程观察作业图的独立安装消费见[作业组件验收](../../records/2026-12-07-foundation-integration.md#独立请求作业调度与协程等待)。数学身份、反射及存档使用同一份类型声明，见[数学身份与场景宿主验证](../../records/2026-12-07-foundation-integration.md#数学身份与场景宿主验证)。
