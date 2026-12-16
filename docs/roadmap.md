<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 路线图

当前交付见 [v0.15.0](versions/v0.15.0.md)，可用接口见[模块参考](reference/README.md)。
以下方向尚未排期，不阻塞已交付版本。确定实施时用 Issue 或 PR 明确范围和验收条件。

## 下游接入

- Foundation M09 由 Gneiss 在实际接入时验证场景读入、异步资源、Jobs 更新和世界销毁。
  Web 平台独立验收未覆盖 Gneiss 联调。真实设备、后端和编辑器集成按[交接规则](design/delivery.md)复核。
- 资源、资产与文件服务归宿主管理，见[退出指南](guides/application-modules-removal.md)。
  已退出模块的资源协程和来源快照复验随之取消。

## 研究与复验

- 新增代表性负载、设备限制或具体接入方时，按[九项研究](../benchmarks/results/2026-12-15-foundation-research.md)复评。
  数学值快路径、对象图和分配器优化需先确认当前实现的瓶颈。
- 旧版分级池与内存域的固定 Linux UBSan、分级池与 small_vector 的固定环境性能复验曾延期。
  Meta 包装器和调度器也缺少当时的固定 Linux 性能数据。具备可重复环境和真实负载时，
  先核对现存实现与旧基线的可比性，再按[基准指南](guides/benchmarking.md)复测。
  旧 Tasks 的完整无异常运行矩阵未验收，扩展支持前需按[当前执行模型](reference/tasks.md)重新界定范围。
- 跨线程事件队列与异步投递需先明确所有权、线程和调度边界，现有保证见[事件参考](reference/events.md)。

## 发布自动化

[下载复核脚本](../scripts/verify_release_download.py)已可用。版本准备、最终提交检查、制品生成和
公开发布仍按[发布指南](guides/release.md)执行。后续优先支持只读预览和门禁，再考虑制品与发布自动化。
公开发布仍需单独授权。
