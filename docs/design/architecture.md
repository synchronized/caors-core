<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Architecture Coordination — v0.264
CAC01–20 已确认。

- CAC01: Caors 定位为通用 C++ 基础设施
- CAC02: 不引入 Gneiss 或 Granit 领域依赖
- CAC03: 优先复用现有 Caors 实现
- CAC04: 不默认重写 Caors Core
- CAC05: 先审计实际能力再决定新增功能
- CAC06: 保留 CAI01–24 原有编号
- CAC07: 按能力领域组织上游审计
- CAC08: 不重复建立已有 Jobs 实施任务
- CAC09: 保留 Integration 模块的解耦思想
- CAC10: 跨模块适配不引入不必要的反向依赖。Thread、Executor、Execution Domain、Access Scope 分离；Domain 不要求独立线程，Executor 串行/并行/亲和性由具体契约决定。Caors 不硬编码 Game/Render/Physics；Execution、Async、Jobs 与领域 Scheduler 职责独立，不建立万能 Engine Scheduler 或 Completion Manager（E01-D01–02、D05）。
- CAC11: GPU Async Adapter 由 Granit 提供
- CAC12: Caors 不定义 GPU 领域 Completion
- CAC13: CPU Backing 与 GPU Allocation 预算分离
- CAC14: 不默认增加完整 Window System
- CAC15: Gneiss Platform 优先使用 SDL3
- CAC16: Math 扩展以 Granit 实际需求为依据
- CAC17: Caors 内部按真实依赖排序，覆盖完整版本；下游需求用于确定能力优先级，不缩减版本范围。
- CAC18: 技术门禁按实际能力声明；正式开发交接须完成 Caors 当前完整版本验收并固定版本，遵守 AFR/SLC，不提前进入 Granit。
- CAC19: 区分已有接口、已实现契约及已验收能力
- CAC20: Caors 上游实施保持独立任务及版本管理

## 上游审计 CI01–18 的现行归属

这里的「上游审计 CI」源于 A2/A3。跨文档引用时注明来源，平台构建 CI01–12、Gneiss 接入 CI（含 CI08/09 修订）及历史验收表各自独立，编号相同不建立任务关系。以下按原分组保留上游约束，具体行为以 CCE、CBS 和对应领域设计为准。

- CI01–03：复用 core::erased_storage；storage_ops 不强制 Type ID；非反射对象不依赖 Meta。
- CI04–07：保留现有 freeze 安全语义；设计包含受控独占写入零拷贝路径；裸指针不逃逸是调用方契约；实际 backend completion 前保留 writer。
- CI08–11：reservation 与 backing 共同保活；slice 不重复计费；先释放分配再归还额度；复制和扩容计入峰值。
- CI12–14：Component Adapter、Asset Loader 复用 Capability；不另建 registry；跨模块自定义 Contract 使用共享类型身份。
- CI15–16：宿主显式代码保活，不恢复应用层 Plugin Manager。
- CI17–18：CAI01/02 共同设计分别验收；零拷贝非首版正确性门禁。

Writer/Backing 具体签名未冻结。先审计分配失败、控制块分配、资源寿命；测试取消与物理完成竞争、最后 slice 释放、复制峰值、零长度、越界、失败不泄漏。不得将裸指针借用结束误称为编译器保证。

CI01–03、15–16 对应 CCE 与 CAI03/05。CI04–11、17–18 对应 CBS 与 CAI01/02。CI12–14 中通用身份和代码寿命由 Caors 支持，Adapter、Loader 与实际注册归 Gneiss。首版复制路径可验证正确性，不能据此关闭 Writer 的实施任务。

## 分发边界与验收

| 原条款 | 独立包应保留的内容 |
|---|---|
| CAC01–05 | 通用基础库定位，复用前核查固定源码、测试与消费者；现有能力按差距处置。 |
| CAC06–08 | CAI 只追踪来源；[路线图](../roadmap.md)列出后续方向，[任务归档](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/history/caors-implementation-v0264.md#n90-a-完整实施任务-dag)保留全局依赖图，JOB 专项沿用原编号。 |
| CAC09–10 | Integration 负责适配。逻辑执行域、物理线程、访问授权相互独立。 |
| CAC11–13 | GPU Adapter、设备完成和退休归 Granit；CPU backing 独立计费。 |
| CAC14–16 | 不把 SDL3 Host、窗口或消费者策略引入基础库。Math 以通用 API 和独立消费者验收。 |
| CAC17–20 | 技术能力按需消费；交接前核验完整必需范围、发布证据与固定版本。 |

跨域引用需保留以下限制。构建基础设施可以共享，各项目自管配置、依赖目录和目标组合，区分 Host Tool 与 Target Runtime。Native 共享必要身份域，Web 按静态组合验证。进程内 type_id 与持久 stable_type_id 分离，身份不能证明访问权、寿命或同步。跨 DLL 的 Category、Callback、Deleter 均须保活代码。通用 Schema 和恢复机制不承诺领域事务。World、IO/VFS、Asset、Physics、Editor、GPU 与 Presentation 的应用行为均由消费者负责。观察完成不能推断领域发布、GPU 退休或宿主关闭。
