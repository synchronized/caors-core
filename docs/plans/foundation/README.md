---
document_id: caors.foundation.docs-index
version: "0.12"
design_status: accepted_target
implementation_status: not_started
updated: 2026-11-30
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->


# CAORS Foundation 统一设计文档索引 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


本批按主题归并，原专题文档保留为迁移证据。所有新版设计文档均是**目标契约**，不等于 CAORS 0.8.0 的已实现行为。已实现 API 请读仓库的 `docs/reference/`。

| 顺序 | 文档 | 范围 | 来源数 |
|---|---|---|---:|
| 1 | [caors-architecture-design-v0.12.md](architecture.md) | CAORS 的定位、需求、八逻辑模块及单物理 Runtime、ABI、Generation、架构决策。 | 4 |
| 2 | [caors-base-design-v0.12.md](base.md) | Base、原生身份、内存资源和容器的目标设计。注意原 Memory 文档中的 Arena/Pool 属 Core 范围，此处保留原完整约束并标注实现模块所属。 | 4 |
| 3 | [caors-core-design-v0.12.md](core.md) | Core 所有权、存储、Callable、Signal、Buffer、Resource Budget，以及不可变 Value / Path / Patch / Diff。 | 2 |
| 4 | [caors-math-design-v0.12.md](math.md) | GLM、数学约定、Transform、Geometry、布局及迁移。 | 1 |
| 5 | [caors-meta-design-v0.12.md](meta.md) | Native Descriptor、Registry、Any / Any Ref、Property / Locator、Method、Capability 和 Registration 的完整目标契约。 | 8 |
| 6 | [caors-serialization-design-v0.12.md](serialization.md) | R07A–F 完整目标设计及 SP01–20 实现细化。 | 3 |
| 7 | [caors-development-plan-v0.12.md](migration-and-validation.md) | 设计/实施/验收状态、重构迁移与技术原型；包含固定源码基线的当前状态摘要。 | 2 |
| 8 | [gneiss-caors-integration-design-v0.12.md](gneiss-integration.md) | Gneiss 作为宿主使用 CAORS 的集成边界，不反向改变 CAORS 基础模块的通用契约。 | 1 |
| 9 | [caors-execution-async-jobs-design-v0.12.md](execution-async-jobs.md) | Execution / Async / Jobs，D01–05 最终决策及验收。 | 会话决策 |

## 补充设计

- [Platform 模块设计](platform-design.md) 的 MVP 已纳入 [v0.9.0 固定范围](../../versions/v0.9.0.md#固定范围)，在 [M08](../foundation-redesign.md#m08-platform-mvp) 实施和验收。

## 维护与版本策略

- 统一设计版本：`0.12`；历史版本由原文件与仓库提交保留，下一轮讨论直接编辑相应主题文档。
- Git 仓库采用不带版本号的固定语义路径；本轮已按固定语义路径导入仓库；导入证据见[记录](../../records/2026-11-30-foundation-design-import.md)。
- API 例子仍为候选；审查摘要或“覆盖旧契约”修订优先；设计/实现/测试三种状态分别跟踪。
- 旧 `caors-integration-design-v0.01.md` 已被 v0.02 替代，本轮只合并 v0.02。
- R08–R10 已归档为统一 Execution / Async / Jobs 文档。
- 旧索引中的 `caors-current-state-v0.01.md` 未随附件提供，也未见于固定提交。已在开发计划中增加经 GitHub 对照得到的**有限现状摘要**，不冒充完整旧实现审计。

## 来源映射

### [caors-architecture-design-v0.12.md](architecture.md)

- `caors-requirements-v0.02.md`
- `caors-architecture-v0.02.md`
- `caors-decisions-v0.02.md`
- `caors-runtime-abi-v0.01.md`

### [caors-base-design-v0.12.md](base.md)

- `caors-base-v0.01.md`
- `caors-native-identity-v0.01.md`
- `caors-memory-v0.01.md`
- `caors-container-v0.01.md`

### [caors-core-design-v0.12.md](core.md)

- `caors-core-v0.03.md`
- `caors-value-v0.01.md`

### [caors-math-design-v0.12.md](math.md)

- `caors-math-v0.01.md`

### [caors-meta-design-v0.12.md](meta.md)

- `caors-meta-design-v0.01.md`
- `caors-meta-registry-v0.02.md`
- `caors-meta-any-v0.01.md`
- `caors-meta-value-ref-v0.02.md`
- `caors-meta-method-v0.02.md`
- `caors-meta-capability-v0.02.md`
- `caors-meta-registration-v0.01.md`
- `caors-meta-review-v0.01.md`

### [caors-serialization-design-v0.12.md](serialization.md)

- `caors-serialization-plan-v0.02.md`
- `caors-serialization-execution-v0.01.md`
- `caors-serialization-codec-v0.01.md`

### [caors-development-plan-v0.12.md](migration-and-validation.md)

- `caors-roadmap-v0.08.md`
- `caors-validation-v0.08.md`

### [gneiss-caors-integration-design-v0.12.md](gneiss-integration.md)

- `caors-integration-design-v0.02.md`



## v0.10 变更与阅读入口

v0.10 以 v0.09 全量归并稿及本会话已确认的 R07D–F、Record/Plan 实现细化为来源。新增章节优先于旧候选；SA28 的 set 便利入口已由 SD54–55 覆盖。该段为 v0.10 历史记录；未修改 GitHub，未运行代码测试。MessagePack 编码表、历史 Schema 选择及其他原型事项仍未冻结。



## v0.12 最终归档入口
十份 Markdown 主文档（含本索引）及来源映射 CSV。R00–R13 主体设计已确认；D01=B、D02–D07=A。发布目标 v0.9.0，Gneiss 无旧 API 兼容层。下一步从[开发计划 / M00](../foundation-redesign.md#批次与依赖)开始，按依赖实施并执行 P0 原型。R11–R13 来源为本会话最终实施讨论与用户确认；v0.11 内容保留。未重新审计 GitHub、未运行 C++ 测试；精确编码、并发协议及其他待验证项仍开放。历史源文档的版本号不变。

## 仓库维护入口

[开发计划](../foundation-redesign.md)维护工作拆分与状态；[版本范围](../../versions/v0.9.0.md)维护发布承诺；
[来源与导入记录](../../records/2026-11-30-foundation-design-import.md)维护附件摘要和映射。
当前已实现行为仍由[Reference](../../reference/README.md)维护，迁移时再回写。
