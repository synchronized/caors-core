<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors 仓库基线

以下保留文档包核对时的路径与工作流。导入时按职责拆分为[目标设计](../../design/README.md)、[实施计划](../../plans/caors/README.md)和[历史审计](caors-design-audit.md)。
基线之后的 `45e8e1c9` 引入共享 Agent 规范。现行规则见[开发指南](../../guides/development.md#维护-agent-规范)，原包导航补丁不再适用。

## 仓库核对记录 · 2026-12-14

本次只读核对 [main 的固定修订](https://github.com/synchronized/caors-core/commit/99db6521cfff3004f43a301811e7e816f4dafc9e) `99db6521cfff3004f43a301811e7e816f4dafc9e`。按路径读取仓库文档与版本定义，未检出用户工作树。

| 核对项 | 证据与处置 |
|---|---|
| 工程与发布 | [工程版本](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/cmake/caors_version.cmake) 为 0.12.0。[发布记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-13-v0-12-0-acceptance.md) 指向 `f224bbee63c69f790bf9c2928685843933b4432b`。记录提交与发布提交分开追踪。 |
| Jobs | [原专项计划](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/plans/jobs/caors-jobs-implementation-plan-v0.41.md) 和 [版本页](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/versions/v0.12.0.md) 已记录 A–F 发布。保留原计划和历史验收。目标计划中的 B–F 共 25 项 Verify 只复核目标差异，先比对已有断言和证据，再决定补测范围。 |
| 目录 | [文档规范](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/DOCUMENTATION_GUIDE.md) 和 [计划索引](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/plans/README.md) 将方案与待办放在 docs/plans。固定修订的 docs/plans/caors 查询返回 404。新增该子树，保留现有 reference、guides、versions、records 和 plans/jobs。 |
| 工作流 | [根 AGENTS](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/AGENTS.md) 推荐完成评审批次后提交推送。按本项目 AGT08，执行这些操作另需明确授权。入口补丁只限定本计划的授权范围，保留其余项目规则。 |
| Skill | [开发指南](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/guides/development.md) 已引用 [caors-dev-flow](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/.agents/skills/caors-dev-flow/SKILL.md)，名称和文件可读取。用于分支、工作树、PR 和版本流程。未验证本地自动发现或调用。 |

固定修订下，`docs/AGENTS.md`、`docs/plans/AGENTS.md` 和 `.agents/skills/{implement-task,audit-dependency,migrate-legacy}/SKILL.md` 三个候选文件逐一查询均返回 404。此结论限于所查路径。共享规范源码、用户本机安装及未提交变更不在核对范围内。AGT 执行步骤由计划内规则提供，无需假设已安装同名工具。

本次没有执行构建、运行测试或关停任务。首次在实际工作区恢复时检查分支、HEAD、工作树差异及生效指令。按 CAORS-000 记录实际基线；有变化时重新核对受影响路径。证据归入现有 docs/records，按配置记录 SHA、命令、结果和限制。
