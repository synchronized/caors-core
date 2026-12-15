<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 基础库实施计划

v0.264 是规划文档的修订号。当前必需实现与独立消费者的验收范围见[主线验收](../../records/2026-12-15-foundation-acceptance.md)。
[按领域查原任务](README.md#按领域查任务)可追溯编号、契约和[完整依赖图](../../records/history/caors-implementation-v0264.md#n90-a-完整实施任务-dag)。

## 发布前待确认

[公共 API 复核](../../records/2026-12-15-public-api-review.md)发现两处原验收未覆盖的边界。发布前按实际承诺核对适用范围，未验收的行为不得列为已通过。

- CAORS-212、220 对应 CMA25。已有四元数旋转等价验收。补充欧拉角输入时应明确轴序、单位与组合方向，并用非交换旋转验证。编辑器显示状态仍归 Gneiss。
- CAORS-040、042 对应 CBE25。现有超限申请会被拒绝。需明确是否增加显式等待增额策略和队首阻塞规则。如纳入，覆盖增额、降额、取消与关闭竞争。

## 后续触发条件

- 发布时沿用 CAORS-258。确定交付版本、平台和制品后，按[发布清单](../../checklists/release-readiness.md)对实际候选提交重验，核对变更说明和交付字节。发布需要单独授权。
- 下游开始接入时，按[交接规则](delivery.md)复核真实后端、设备、编辑器与场景。若独立消费者未覆盖的缺陷影响库契约，按原任务编号恢复处理并补回归测试。
- 新增性能目标、代表性负载或宿主需求时，再评估以下独立研究。研究项没有统一的通过结论，也不阻塞本轮基础库交付。

| 领域 | 原编号与需要的输入 |
| --- | --- |
| [基线](../../records/history/caors-implementation-v0264.md#m0-baseline)及[数据](../../records/history/caors-implementation-v0264.md#m6-data) | 006、131、133 需要代表性数据规模、持久摘要或增量写入需求及对照测量。 |
| [日志](../../records/history/caors-implementation-v0264.md#m7-logger)及[追踪](../../records/history/caors-implementation-v0264.md#m8-trace) | 166、171、197–199 由后台分发、导出协议、静态入口、分析器接入需求或实测开销触发。 |
| [数学](../../records/history/caors-implementation-v0264.md#m9-math) | 218 需要精度、布局和批量运算负载证据。 |
