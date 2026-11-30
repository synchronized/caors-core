---
document_id: caors.foundation.consolidated.gneiss-caors-integration-design
version: "0.12"
design_status: accepted_target
implementation_status: not_started
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-11-30
source_documents: 1
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Gneiss Caors Integration Design — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：Gneiss 作为宿主使用 CAORS 的集成边界，不反向改变 CAORS 基础模块的通用契约。

## 阅读导航

1. [Gneiss / CAORS 集成现行基准](#专题-01gneiss--caors-集成现行基准) — `caors-integration-design-v0.02.md`

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。


---

## 专题 01：Gneiss / CAORS 集成现行基准

*来源：`caors-integration-design-v0.02.md`，保留原始决策编号与验收条件。*

## Gneiss / CAORS 集成设计

CAORS Foundation Redesign v0.01 为目标基础设施契约，非已交付依赖。审查基准 v0.8.0 / ee680d5e4bd2468e67cc7f8834d066513f3e0032. CAORS 提供 Base/Core/Math/Meta/Serialization/Execution/Async/Jobs；Gneiss 提供 IO/VFS/Asset、World/ECS、Application、Editor 及领域系统，Granit 独立。保留 caors::caors，锁定经验证 commit/version，互操作 DLL 共用同一 Runtime，Web static。直接使用 CAORS 类型或必要薄 alias，不复制实现。宿主显式拥有 Registry/Executors/Async/Jobs；World scope、帧、模拟时间、IO producer drain 由 Gneiss 决定。启动加载 Gameplay DLL，首版不任意卸载；Standalone Play 独立进程。Schema-first Editor 已确认。

旧 Gneiss 设计保留为需求/历史来源，不在 CAORS 尚未验收时删除实现或宣称替代完成。CAORS 已归档目标契约优先用于对应基础设施重构；领域契约仍由 Gneiss 维护。Math/Value/Meta/Serialization 已归档目标设计；Execution/Async/Jobs 已归档。接入前验证 ABI、跨平台、内存、身份、取消与关闭；不锁定未发布的新 API。CAORS 索引 caors-docs-index-v0.12.md（独立 Project 文件，Git 导入后使用固定路径）。

### 设计权威迁移
Base/Core/Memory/Container/Math/Value 以 CAORS 索引 v0.02 为目标权威；Gneiss 原文仅历史或未覆盖需求核对，不再作为独立实现任务。Meta/Serialization/Execution/Async/Jobs 原设计暂作为迁移输入，CAORS 专项完成后再退出现行索引。旧实现说明仍对应原提交。
属性稳定逻辑名称：Meta string_name，Core string；无 property_id/Property GUID。Prefab Override、Schema-first Editor（已确认）及领域迁移归 Gneiss。
### Gneiss 专属使用约束
Application/World 持有执行设施、任务 scope 与帧/模拟时钟；IO producer drain 与 executor 停止交错，禁止提前销毁资源。Frame/World/Asset/Render 决定资源寿命及预算，GPU/OS/第三方内存独立统计；scratch 不跨 await，跨线程/帧数据长期拥有。IO/Asset/GPU 上传共享不可变 buffer，按 backing 容量计费，slice 不重复计费；预算凭证随最后 owner 释放。World Local TRS、World Matrix，keep_world 分解失败不改变层级；Importer 转换源坐标，Render 决定 Reverse-Z/Y 翻转与 GPU layout；禁止直接 memcpy 假设。领域 GUID、Handle、资产格式、Prefab Override、Editor 多文档事务由 Gneiss 维护。
### 迁移门禁
旧 core-refactoring、memory、container、math 退出现行设计列表但保留原文件；尚未逐条验证所有历史契约覆盖，实施前对照原文，特别是 buffer clone/预算缩容、erased_storage copy ops、UTF8/容器细节。不得以简略新文档静默删除未覆盖需求。旧 refactoring-roadmap 与 architecture-review 暂作历史迁移输入，不执行其旧基础设施实现任务。

---

## 来源与实施说明

- `caors-integration-design-v0.02.md`：Gneiss / CAORS 集成现行基准

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。


## v0.10 Serialization 集成补充

宿主构建 Registry+Plan Set 后共同发布；显式添加动态组件/资产 root。执行仅传 plan 与 options，宿主保活 owner 和代码。Schema Set 可独立导出并加载，不依赖 Gameplay DLL；Editor Metadata 独立关联 GUID/逻辑路径。Scene/Prefab 推荐 schema-guided JSON，通用 Value 交换可 self-describing；领域文档版本独立于类型 Schema Version 和 Format Version。宿主保留历史 Schema Snapshot/版本清单，读取旧文档头→源 Schema 解码→领域/类型迁移（宿主编排）→目标验证→Prefab/Override/Reference 处理→Native 构造→领域事务提交。CAORS Path Mapping 不决定 Override 冲突；Gneiss 保留意图、处理 unresolved/removed、Rebase、多文档事务。文件原子替换由 IO 层负责；不将资产加载/引用解析/业务激活塞入 Serialization。



## v0.11 执行集成
Application 显式拥有 game/render manual executor、后台 pool、timer、async_runtime、job_scheduler；World/Asset 使用子 scope。帧内有限 poll/pump，native 可显式 help_until，Web 不阻塞。IO completion 保活 producer/buffer；关闭交错 drain，先结束领域操作再停止 executor。详见 [caors-execution-async-jobs-design](execution-async-jobs.md)。


## v0.12 R13 最终接入契约
D07=A：Gneiss 统一迁移，不维护旧 API 兼容层；锁定已验证 CAORS commit/version，D06 目标 v0.9.0。CAORS 不反向依赖 Gneiss，Granit 独立。Application 显式组合 game/render manual executor、后台 pool、timer、async_runtime、job_scheduler、registry/plans/schemas 及领域服务；成员声明与析构顺序按真实依赖设计，不作为全局 Service Locator。

Reflection Generation 同时发布 registry_ref、plan_set_ref、schema_set_ref：注册→freeze→显式 root 收集→plan 编译→schema 导出→一致性验证→发布；失败不替换当前 generation。旧使用者保活旧 owner 与代码。Schema 可独立交给 Editor。

IO 使用 buffer/external completion/cancellation；VFS 使用 Result/Buffer/Task；Importer 使用 Jobs/Math/Serialization；Asset Loading 使用 Runtime/Shared Operation；Metadata 使用 Value/Schema/Migration；Cache 使用 shared buffer/resource budget；引用使用 GUID/Identity Reference。挂载、GUID 路径映射、资产依赖图、Import Pipeline、领域 handle、GPU 创建仍归 Gneiss。

帧顺序候选：时间/输入/平台事件→Game Executor 有限 poll→普通 World/ECS update 与 CPU DAG→必要 Job 同步（native 显式 help_until）→Render Preparation→Render Submission→延迟销毁/帧资源回收。Web 不阻塞，跨帧 Job 由领域状态机管理。World/Asset/Application Scope 管理长期异步操作；关闭按执行体系交错 drain。

Scene/Prefab 使用 Value、Identified Sequence、Path/Patch/Diff、Schema、Migration、Plan、Identity Reference；Entity/Component 创建、父子关系、引用解析、激活、Override 冲突及事务由 Gneiss 编排。离线 Editor 使用 Schema/Value/Editor Metadata，无 Gameplay DLL；运行时检查使用 Meta/Any Ref/Value Ref/Capability/Plan；共享逻辑路径、稳定字段名称和 GUID，不共享原生指针。首版独立 Play 进程，不任意热卸载 DLL。

最小纵向验收：读取 Scene→源 Schema 解码/迁移/目标验证→构造 GameObject/Component→异步加载 Mesh/Texture→Jobs 更新 Transform→Game Executor 发布→销毁 World→取消并 drain 全部关联操作。验证无悬空访问、资源泄漏及未完成回调。此原型未实施；Gneiss 领域细节另行设计。
