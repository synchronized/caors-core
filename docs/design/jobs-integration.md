<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Jobs Integration — v0.264
已确认 CJI23–58，细化 CAI08–12/24；保留 CJI01–22 和 Jobs v0.41 原件。

- CJI23: ECS Execution Plan 与 Job Graph 分离
- CJI24: GPU Execution DAG 与 CPU Recording DAG 分离
- CJI25: 不机械转换全部 GPU Dependency Edge
- CJI26: 保留 Continue Independent 默认失败策略
- CJI27: 支持可选 Cancel Remaining 策略
- CJI28: 失败后停止领取节点以 Scheduler 观察为准
- CJI29: Job Failure 不提供领域事务回滚
- CJI30: Gneiss 管理 Frame Failure 与事件发布
- CJI31: 优先复用现有 await_job
- CJI32: Await Job 接纳失败需要明确观察语义
- CJI33: Await Job 不等于 Scope-owned Execution
- CJI34: Run Terminal 不等于 Scheduler Drain
- CJI35: 执行存储与历史观察状态分离
- CJI36: CAI10 复用 CJ129–130 / JOB-011
- CJI37: 不默认认为 Job Graph 可并发 Run
- CJI38: 独立 Binding 不证明 Callable 可重入
- CJI39: Graph Budget 与 Run Budget 分离
- CJI40: Run 接纳前准备必要执行容量
- CJI41: 接纳失败不执行任何节点
- CJI42: 不强制预留所有业务 Callback 内存
- CJI43: Node Scratch 不跨节点保活
- CJI44: 跨节点数据使用明确 Run 或领域存储
- CJI45: Jobs Profiling 优先复用 Trace / Counter
- CJI46: Dependency Wait 与 Execution Duration 分离
- CJI47: Profiling 具有可选观察粒度
- CJI48: Benchmark 与 JOB-008 协调
- CJI49: Scope-owned Run 在 Admission 时建立责任
- CJI50: Scope 接纳失败不启动未受管理的 Run
- CJI51: Scope Cancel 可传播协作取消请求
- CJI52: Scope Join 考虑实际领域依赖释放条件
- CJI53: Scope-owned Job 优先通过 Integration 实现
- CJI54: Jobs Core 不强制依赖 Async Runtime
- CJI55: CPU Job 不默认阻塞等待外部 IO/GPU
- CJI56: Granit 不默认创建独立 Worker Pool
- CJI57: CPU Executor 由宿主统一规划
- CJI58: 不重复建立已有 JOB 实施任务

## 实施协调
CAI08 对接 JOB-006；CAI09 复用 await_job，接纳错误由 CAORS-102 与 078–080 协调；CAI10 对接 JOB-011；CAI11 与 JOB-011/CBE 协调；CAI12 对接 JOB-008；CAI24 与 CAI20–23 协调。Scope 接纳必须先于 Run 启动，失败释放预留；实际依赖释放后才归还 Scope activity；await_job 观察完成不代替该责任。CAORS-090/105 共享实施，104/193 共享观测，不重复建立 JOB 任务。首版独立 CPU graph 或排空后复用，不要求并发运行同一 graph。验证失败/取消竞争、历史观察不保活业务、预算失败无节点执行、scratch 不逃逸、宿主共享 executor。API 签名未冻结。
