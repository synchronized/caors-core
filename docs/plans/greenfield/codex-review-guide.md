---
document_id: caors.greenfield.codex-review-guide
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Codex 独立技术审查指南

## 1. 审查任务

以 [Doc Index](README.md) 为入口，审查候选架构而不是替其辩护。当前目标是获得可复现证据，不是实现整个 CAORS。读取全部活动文档、[原型计划](prototype-validation-plan.md)、[设计差异](design-delta.md)。如比较 0.9.0，固定实际仓库 commit，引用文件与行号；不得从旧摘要推断现有行为。

## 2. 工作顺序

1. 只读审查：列出文档冲突、未定义语义、过度抽象、依赖与寿命风险；区分已证实问题与推测。
2. 复核顶级及内部白名单、公共 include、模板实例化、ADL/ODR、CMake PUBLIC/PRIVATE/INTERFACE、ABI 和运行时初始化图。没有代码的边标记为设计声明。
3. 对 P00–P05 分别提出最小原型方案、替代方案和反例；先取得用户对实验范围及工作树的授权，再编写实验代码。
4. 按原型计划执行测试，保存失败证据；环境不可用则 blocked。不得修改测试以掩盖失败。
5. 提交独立审查报告及 ADR 建议，等待用户确认；不自行冻结 API、不修改生产实现、不提交或推送未经授权的变更。

## 3. 必审问题

| 领域 | 质疑方向 |
|---|---|
| Base/Platform | Result 跨态、异常策略、VM 真实语义、平台能力降级 |
| Memory/Containers | bootstrap 是否真的独立；allocator 嵌套传播；资源等价与寿命 |
| Identity/Core | token 是否可靠；显式登记是否过度；完整对象地址、SBO、重复抽象 |
| Data/Math | 数值限制是否妨碍引擎；深树析构；GLM 宏及坐标约定 |
| Diagnostics/Events | 重入、注销屏障、回调锁、实时成本 |
| Execution/Async/Jobs | 预约是否必要；拒绝所有权；关闭线性化；单线程与 DAG 可见性 |
| Meta/Serialization | 注册代与代码 lease；借用；wire profile；恢复原子性 |
| Integration | 适配器精确依赖、traits 唯一声明、跨模块寿命 |

## 4. 问题记录格式

每项使用 CR-xxx，包含严重度（blocker/major/minor）、关联文档章节及契约、实际证据、最小反例、影响模块、候选修复、替代方案、性能/复杂度代价、需用户决定事项。区分 design_conflict、implementation_risk、verified_defect、open_question。未执行的实验不能标 verified_defect。

建议报告结构：摘要；审查范围及 commit；依赖检查；问题表；Pxx 证据索引；性能对照；ADR 建议；剩余风险；是否建议冻结。每个 ADR 包含背景、选项、决策建议、拒绝其他选项的理由、影响文档、回退条件。不要直接改写基线。

## 5. 可直接交给 Codex 的首轮任务

```text
从 docs/plans/greenfield/README.md 阅读 CAORS greenfield v0.07 索引及其活动文档。
先做独立只读技术审查，不实施生产代码，不默认候选设计正确。
以 R01–R17、P00–P05 为重点，核查循环依赖、内存递归、
allocator 传播、跨 DLL 类型身份、代码寿命、续体预约与关闭。
按 ADR-001–003 对照 R15–R17，重点核查 P12 的 Tagged 路径与浮点往返、P03 的能力查询和 P05-A 的满载排空。
如引用 CAORS 0.9.0，固定 commit 并给出源码位置。
输出 CR 问题清单、反例、替代方案、最小原型方案及复现条件。
明确哪些结论来自文档、源码、实验或推测。
没有用户批准，不修改生产仓库，不冻结 API，不推送代码。
```

## 6. 审查出口

P0 未关闭则仅允许继续验证；P1 需明确责任和延期边界；P2 不阻塞。设计修改须经用户确认并同步架构、契约、模块设计、审查、Delta 和 Index。下一版记录实际证据与 ADR，不把计划标记为已执行。

## 7. v0.07 定向审查
优先核对 ADR-001–003 / R15–R17：固定 0.9.0 commit，引用 Value 种类、NaN 相等、Tagged Path、Capability type_id 查询及 reserve_continuation() 源码位置。执行 P12 的两个往返/Patch 示例、P03 能力查询及 P05-A 满载关闭实验。先验证现有机制，再比较替代方案；未经授权不修改生产代码。
