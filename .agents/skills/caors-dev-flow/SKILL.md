---
name: caors-dev-flow
description: 处理 CAORS 单人开发中的需求变更、工作树切换、实验分支、PR 去向与版本收口。适用于选择开发起点、合并目标或核对实际集成进度。
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 开发流程

从当前检出的仓库根目录工作。工作树位置、日常分支约定见 [开发指南](../../../docs/guides/development.md)。

- **核对版本计划**：处理版本开发时，在承接实现的分支上打开 `docs/versions/` 中的对应版本页，沿链接检查实施计划和验收入口。若计划只在独立 PR 中，指出缺口和同步路径；按[开发指南](../../../docs/guides/development.md#开发到发布)维护同一份计划。
- **跟进需求变化**：复用功能分支和已有 PR，将已确认的变更、理由和验收条件写回当前计划。遇到插单或实验，先判断是否需要继承当前提交，再按[单人功能开发](../../../docs/guides/development.md#单人功能开发)选择分支起点与工作树。
- **选择目标分支**：判断其他版本任务延期时，这项改动单独进入 `main` 能否保持调用方正常工作。能独立交付就向 `main` 提 PR。确需跨模块同步切换时，子 PR 指向临时集成分支，汇总 PR 指向 `main`，写清能结束该分支的验收条件。
- **核对 PR 去向**：从仓库内运行 `python scripts/pr_flow.py --base main --integration <集成分支>`。报告按精确提交的祖先关系判断。遇到 squash、rebase 或后续回退，结合已合并 PR 与差异核实实际内容。用户询问批准情况时另查 GitHub 的 review decision 和评审记录。
- **收口重复 PR**：核对旧 PR 最新提交已进入汇总分支，并检查未处理的讨论。建议关闭时给出承接的汇总 PR；执行前按用户授权区分创建、关闭、合并和删除。查询请求只返回结论。
- **回收工作区**：用 `git worktree list` 区分检出目录与分支引用，核对未提交和未推送的工作。移除 detached 工作树前确认其提交可找回。按用户指定的本地或远端范围清理。
- **版本准备**：独立功能验收后即可进入主线。到版本收口时按[发布指南](../../../docs/guides/release.md)及[发布清单](../../../docs/checklists/release-readiness.md)处理候选提交、验证与制品。根据[CI 策略](../../../docs/guides/ci.md)选择检查，发布授权以当前任务为准。
