<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors 执行与授权 — v0.264
Accepted.

- DAP01: AGENTS 稳定入口
- DAP02: 不承载完整架构
- DAP03: 按领域确定唯一权威；设计定义目标，源码证明实现，证据证明验收，不按日期或详细程度裁决冲突。
- DAP04: Development 管理实施约束
- DAP05: Implementation Policy 仅保存长期实施规则。
- DAP06: Plan 仅维护剩余工作，完成后移出。
- DAP07: Status 集中保存轻量完成摘要，允许批量共享证据。
- DAP08: Migration Map 完成使命后归档，不作为当前实施入口。
- DAP09: Skill 管理重复流程
- DAP10: Skill 不复制领域设计及实施政策。
- DAP11: Skill 引用正式文档
- DAP12: 共享流程规范
- DAP13: 仓库独立 Skill
- DAP14: 无强制跨仓库 Skill 依赖
- DAP15: 优先 implement-task
- DAP16: 支持 audit-dependency
- DAP17: 支持 migrate-legacy
- DAP18: Git 文档稳定文件名，历史由 Git 管理。
- DAP19: 完整讨论归档版本化；正式仓库按职责提取，不复制完整归档。
- DAP20: Agent 不擅自解决架构冲突；L1 私有实现自主决定，L2 未冻结公共 API 在任务授权内细化并记录、同步权威文档，L3 已确认架构/公共契约变化必须请求用户确认；冲突报告证据、影响及建议。
- DAP21: Design、Naming、API、Implementation、Verification 五维独立；实际证据按必要粒度集中记录，源码未知不等于未实施。
- DAP22: AGENTS 仅全局规则变化更新
- DAP23: Skill 不存任务状态
- DAP24: 同一契约唯一权威；直接修订、减少重复；临时文档完成使命后合并有效结论并退出实施入口；Design/Plan/Status/Evidence 以稳定 Contract ID/Task ID 关联，不复制契约，不建立通用状态数据库。当前契约直接整合已确认修订，历史补充不作为覆盖指令；合并保留权威 ID 和历史映射，废弃 ID 不复用。区分 Current Contract、Candidate、Historical Evidence、Superseded/Retired；退役组件归 Matrix，废弃符号归 Symbol Inventory，否决方案归领域 Non-goals，不未经确认恢复。旧示例按语义重写，不机械替换或冻结候选签名。证据记录实际 commit 或明确 Blob SHA、范围、配置及结果，历史验证不自动成为当前验证。任务区分 Implements、Verifies、Depends On、Supersedes，保留历史 Task ID，避免重复实施。轻量静态检查与人工语义审查结合，最终引用及版本验收归 F06（D04-D01–08）。

## B06-D01–06（Accepted）
- design_status / naming_status: candidate, accepted, superseded；api_status: illustrative, candidate, partial, accepted, superseded；implementation_status: unknown, planned, in_progress, implemented；verification_status: unverified, partial, verified, failed。按文档、章节、契约或符号表达，差异才细化；unknown 不等于 planned。
- Accepted API 约束明确确认的签名与语义；Candidate API 待实际依赖及可行性核验；Illustrative Example 仅解释意图；Pseudocode 仅解释流程；Historical Example 不作为当前实施依据。未标注示例不得仅凭文档 Accepted 推定签名冻结。
- 候选 API 经源码/依赖审计及必要编译或原型验证后按授权确认；不要求 N8 冻结全部 API 或逐项建立原型任务。目标 API 确认不证明已实现。
- 执行时核验实际 commit、平台、配置、命令、结果及范围；持久化仅集中摘要及证据引用；跨平台分别记录，编译不等于运行验证。相关变更重新评估受影响的当前验证状态，保留历史证据；无关变更不自动使全项目失效。
- L1/L2/L3 遵循 DAP20；任务状态及证据归实施记录，架构文档不维护重复实时任务进度。

## F05 持续实施模式（Accepted）
AGT01 单任务、批次、持续计划、Verify、Release 为执行模式，不强制独立 Skill。AGT02 默认仅当前项目，Caors→Granit→Gneiss。AGT03 按实际 DAG 选择可执行批次，完整版本目标不缩减。AGT04 每批检查现有实现及权威契约，按差距实施。AGT05 必需验收通过才关闭任务，集中轻量记录。AGT06 L1/L2 授权内自主推进；L3 请求确认，阻塞仅影响相关任务。AGT07 会话预算耗尽时保留可恢复工作区与剩余计划，不虚报完成。AGT08 不擅自提交、推送、发布或切换下游项目。AGT09 不默认创建逐任务报告、进度数据库或重复任务清单。AGT10 全部版本必需契约与发布门禁满足才报告版本完成。

## 仓库工作流

沿用根 AGENTS.md 与 DOCUMENTATION_GUIDE.md。按实际任务在工作分支上操作。未获得明确授权时停在本地工作区，不提交、推送、发起 PR 或发布。分支与版本事务见[开发指南](../../guides/development.md)和 [dev-flow 项目适配](../../../.agents/skills/dev-flow/references/project-adaptation.md)。按全局计划选择任务，检查权威契约、现有实现与调用点，再按差距执行。审计时记录实际 SHA、工作树、符号、断言和未验证范围。只读审计不授权修改生产代码。
