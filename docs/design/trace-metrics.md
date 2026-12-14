<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Trace / Metrics — v0.264
CTM01–44 已确认；实现与测试待完成。继承 CDL、CCE、CAE、CJI、GDT。

| ID | 契约 |
|---|---|
| CTM01 | Logger、Trace、Metrics、Report 保持独立 |
| CTM02 | 保留同步 scoped_zone |
| CTM03 | Disabled Zone 不进行不必要时钟读取 |
| CTM04 | Zone 表达同线程执行区间 |
| CTM05 | Async Span 表达逻辑操作寿命 |
| CTM06 | 支持跨线程 Span |
| CTM07 | Instant Event 独立于持续区间 |
| CTM08 | Operation Latency 与 CPU Execution 分离 |
| CTM09 | Coroutine 挂起时间不计为 CPU 执行 |
| CTM10 | Trace ID 与 Span ID 具有明确语义 |
| CTM11 | Logger Context 不等于 Span ID |
| CTM12 | 不强制所有日志属于 Trace |
| CTM13 | 支持可选跨领域 Correlation |
| CTM14 | TLS 不作为异步 Context 唯一权威 |
| CTM15 | 异步 Context 随实际执行状态传播 |
| CTM16 | 首版优先显式 Context 传播 |
| CTM17 | 自动传播遵守 Symmetric Transfer 契约 |
| CTM18 | 研究轻量静态 Tracer 入口 |
| CTM19 | 保留显式 Trace Sink |
| CTM20 | Trace Session 具有独立捕获寿命 |
| CTM21 | Session Identity 防止迟到记录污染 |
| CTM22 | 捕获边界不完整区间明确标记 |
| CTM23 | Trace Buffer 具有独立容量预算 |
| CTM24 | 不强制复用 Log Record 格式 |
| CTM25 | 首版优先预分配 Trace Storage |
| CTM26 | Trace 满载不无限阻塞业务 |
| CTM27 | 丢弃及不完整记录可观察 |
| CTM28 | Per-thread Buffer 根据测量决定 |
| CTM29 | 保留 Counter 单调累计语义 |
| CTM30 | Gauge、Peak 与 Counter 分离 |
| CTM31 | Histogram 按实际需求引入 |
| CTM32 | 不强制全局 Metrics Registry |
| CTM33 | 领域定义自己的 Metrics Snapshot |
| CTM34 | 多指标读取一致性具有明确契约 |
| CTM35 | Executor Work Item 与 Job Node 计时分离 |
| CTM36 | Jobs Profiling 继承 CJI 契约 |
| CTM37 | Memory Metrics 与 Allocation Trace 分离 |
| CTM38 | 逐次分配日志不作为默认监控 |
| CTM39 | 诊断递归不破坏业务内存操作 |
| CTM40 | Leak Report 不依赖普通日志可靠交付 |
| CTM41 | 异步 Trace 遵守文本及代码寿命 |
| CTM42 | 外部 Profiler 作为可选 Integration |
| CTM43 | CPU/GPU Clock Domain 遵守 GDT |
| CTM44 | 诊断性能优化以实际 Benchmark 为依据 |

## 实施
Zone 同线程 RAII；Span 跨线程逻辑寿命；Instant 为瞬时事件。显式 Context 优先，TLS 仅投影；对称转移逐帧语义需验证。Session 独立 generation，限定捕获首版 Drop New，迟到记录不得污染新会话；完整区间接口无法单独证明捕获边界的活动区间，需要登记或明确忽略策略。静态 tracer、具体 API 未冻结。

| 任务 | 内容 |
|---|---|
| CTM-A | 审计 Trace Sink/Observer/测试 |
| CTM-B | 同线程 Zone |
| CTM-C | Async Span/Instant |
| CTM-D | Context/Correlation |
| CTM-E | 有界 Buffer |
| CTM-F | Session 生命周期 |
| CTM-G | Counter/Gauge/Peak |
| CTM-H | Jobs Profiling 与 CAI12/JOB-008 协调 |
| CTM-I | Coroutine Profiling 与 CAE 协调 |
| CTM-J | Memory Metrics/Allocation |
| CTM-K | Export/外部 Integration |
| CTM-L | Native/Web 性能及寿命验收 |

验收：禁用开销、跨线程关联、捕获边界、满载、重入、代码卸载、无异常构建、实际性能。

## CA-Audit-06 当前源码证据
已有同线程 scoped_zone、trace_sink、饱和 counter、execution_trace；跨线程 Span、Session 与独立 Buffer 尚待扩展及全库核验。
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`，仅头文件审计。
