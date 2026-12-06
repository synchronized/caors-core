---
document_id: caors.greenfield.adr
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 架构决策记录

本轮依据用户提供的 0.9.0 源码审查反馈及 v0.06 文档；修订方向已获用户同意，具体 API 与实现未冻结。ADR-003 的源码复核与实验见 [P05-A 记录](../../records/2026-12-06-greenfield-p05.md)。

| ID | 决策 | 拒绝方案及原因 | 验证 | 待定 |
|---|---|---|---|---|
| ADR-001 | f32/f64、NaN/Inf、Tagged 一等值；显式 payload Path | 有限 f64 丢失原生类型与特殊值；遗漏 Tagged 破坏一致性 | P12 / V-D04/05 / V-S06 | 标签类型、位级保真、wire grammar |
| ADR-002 | capability<T>() + type_id | 普通能力强制 GUID/版本增加登记成本 | P03 / V-R04 | 跨 DLL 身份实现；外部协议按需定义 |
| ADR-003 | 保留续体预约，场景按作用域协作取消并排空 | 强制销毁运行中的脚本无法保证场景对象的清理顺序 | [P05 已验收](../../records/2026-12-06-greenfield-p05.md) | 真实游戏负载中的帧预算 |

若原型反证，记录 commit、复现步骤、失败证据及替代方案，提交用户确认后同步修订所有相关文档。
