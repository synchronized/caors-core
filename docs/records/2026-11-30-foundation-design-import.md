<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Foundation v0.12 设计导入与规划记录

## 输入与基线

2026-11-30 用户要求依据 caors-foundation-design-v0.12.zip 规划开发计划与版本内容。
附件含 10 份 Markdown（含索引）及 1 份 CSV；设计版本 0.12，软件目标版本为 0.9.0。
附件声明的代码基线 ee680d5e4bd2468e67cc7f8834d066513f3e0032 与本轮开始时 origin/main 一致。
附件 SHA-256：`90ecc398072d374c8d834a8d438ccfe9446e0c158b7559b68b745877a572069c`。

本轮仅导入目标契约及制定计划，没有实施 M00 源码审计、P0 原型或运行 C++ 测试；
原 v0.8.0 验收不能充当 v0.9.0 目标已通过的证据。原始附件保留在用户附件目录，不纳入提交。

## 职责和转换

[目标设计索引](../plans/foundation/README.md)是目标契约入口，[开发计划](../plans/foundation-redesign.md)
是活动任务状态入口，[v0.9.0](../versions/v0.9.0.md)是版本范围入口，当前 Reference 保持已实现行为。
源文档正文和决策编号保留；仅增加仓库职责说明、许可证头（缺失时）、规范文件名，转换包内相对链接及专题导航锚点。
历史“未提交到仓库”表述作为来源时点描述，导入后的实际状态由本记录维护。

[来源映射 CSV](foundation-design-source-map.csv)保留原 source/destination/section 并新增仓库路径列；
它记录设计文件归并关系，不证明全部历史需求已经覆盖。M00 仍须核对旧原文、代码与 Gneiss 实际消费。

| 原始文件 | 原始 SHA-256 | 仓库目标 |
| --- | --- | --- |
| caors-docs-index-v0.12.md | `1e85db6fe4ccc49bd1e1da981e06741c9793c3f1eac805c4ee85eadb06b9e1bf` | [README.md](../plans/foundation/README.md) |
| caors-architecture-design-v0.12.md | `e24fa1f5fff57528fbe4b2cae83fd7934cb2b053d5a691983b2d582cc5f25c22` | [architecture.md](../plans/foundation/architecture.md) |
| caors-base-design-v0.12.md | `dec2d227597718b9dd58880980f765ac418bd1e5231cba279d00387b279e9759` | [base.md](../plans/foundation/base.md) |
| caors-core-design-v0.12.md | `dbf60430a5d6e958a17d9a8d1eb27a0a8b39fa550322709e3197e218dc3e3507` | [core.md](../plans/foundation/core.md) |
| caors-math-design-v0.12.md | `d8e7277f97a9f028bc490196f052ab65fcb7ed5b205730037485d5894753a429` | [math.md](../plans/foundation/math.md) |
| caors-meta-design-v0.12.md | `636a402fdd3cbce8c7168a351cffa394e7bdefd4f04496d7ef7367e6187d0678` | [meta.md](../plans/foundation/meta.md) |
| caors-serialization-design-v0.12.md | `8870ba674b98ea2201f2236eb0a18cb86eca4900aed89c52d318b13de78aee05` | [serialization.md](../plans/foundation/serialization.md) |
| caors-development-plan-v0.12.md | `9be5eb98dfee49ee29511768db80ddf6b0ca5e27cb316fad1e5305fb997340cb` | [migration-and-validation.md](../plans/foundation/migration-and-validation.md) |
| gneiss-caors-integration-design-v0.12.md | `1ebe825435ed675169daa10fef41fd1368a4d10b4b3d230bc70b5eb54af851d1` | [gneiss-integration.md](../plans/foundation/gneiss-integration.md) |
| caors-execution-async-jobs-design-v0.12.md | `beec99d2781e270e945bef528e57ba33cf3d0b589dd0501265d6c79c4cc126ef` | [execution-async-jobs.md](../plans/foundation/execution-async-jobs.md) |

## 本轮验证范围

本轮文档检查通过：770 个本地链接/锚点无缺失；10 份来源 Markdown 的 SHA-256 与导入表一致；35 行来源映射的原字段保留且目标文件存在；24 个变更/新增文件通过 UTF-8/LF 检查；`git diff --check` 无错误。

检查使用本机 `build/v080-doc-audit.py`、`build/verify-foundation-import.py` 与 Git；这些是工作区检查脚本，不是新增发布工具。纯文档变更未运行 C++ 构建、测试或完整 CI，不据此声明新设计已验证。
没有修改工程版本、现有 API 或当前版本的实现状态，也没有创建 v0.9.0 标签。
后续实际审计、测试、性能和集成证据按批次另建记录，不持续追加到本导入记录。
