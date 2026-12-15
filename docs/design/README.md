<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 目标设计

本目录按领域维护基础库的目标行为。设计中的“已确认”指目标约束，候选签名仍需结合实现和调用方验证。
查可用接口请看[模块参考](../reference/README.md)和当前头文件。跨项目依赖见[交接规则](delivery.md)，验收见[版本索引](../versions/README.md)。

下表按领域查找契约。跨模块工作先看职责边界，再查相关模块。例如，核对取消后的资源归还时，同时查看异步与 Jobs 接入。

| 领域 | 入口 |
|---|---|
| 范围与依赖 | [职责边界及上游 CI](architecture.md) · [平台、构建和 CI](platform-build.md) |
| 符号与 ABI | [命名空间](namespace-policy.md) · [公共名称](naming.md) |
| 内存与错误 | [字节存储](byte-storage.md) · [错误与代码寿命](core-error-lifetime.md) |
| 执行 | [预算与执行器](budget-execution.md) · [异步与取消](async.md) |
| Jobs | [作业图](jobs.md) · [接入与排空](jobs-integration.md) |
| 数据与计算 | [Data、Meta、序列化](data-meta-serialization.md) · [Identity 与 Meta 重构规格](meta-identity-refactor.md) · [数学](math.md) |
| 诊断 | [日志](logging.md) · [Trace 与 Metrics](trace-metrics.md) |

上游审计 CI08 讨论 backing 与额度共存，平台 CI08 要求独立验证无异常配置。引用时带上来源。
