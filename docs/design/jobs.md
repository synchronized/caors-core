---
document_id: caors.jobs-design
version: "0.264"
design_status: confirmed_target
implementation_status: tracked_in_implementation_plan
caors_release_baseline: "0.12.0"
updated: 2026-12-14
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Jobs Design — v0.264
## v0.41 最终一致性契约（已确认，优先于历史草案）

- CJ128 Graph 执行权与终态一致：终态可见前旧 Run 停止访问 Callable 并释放 Busy；旧驱动不得清除新 Run 的执行权。完成回调可重新提交，但仍受新接纳限制。
- CJ129 区分 Run Terminal、Completion Delivery、Storage Release、Scheduler Drain、Executor Stop；历史观察句柄不阻止排空。
- CJ130 执行存储与观察状态分离：尽早释放 Binding、子图、Graph 引用及 Workspace；用户析构在锁外，保留必要终态信息及其 allocator/code 生命周期。
- CJ131 统一接纳失败保证：静态失败无节点启动，归还许可及 Busy；尽量保留输入。先完成可失败准备再接管参数；强输入保证可要求 noexcept move，其他类型须明确较弱保证或预构造方案。
- CJ132 Joined Subgraph 在父回调返回且 Scratch 清理后启动；接纳不等于发布，父失败时未发布子图安全清理。父写入对子节点可见。
- CJ133 Close 拒绝新顶层 Graph，不等于 Cancel；既有 Run 可在资源约束内接纳必要子图。Executor 已关闭时新增一次性许可可能失败，必须安全终止或处理错误。
- CJ134 终态优先级 Failed > Cancelled > Succeeded；仅实际记录的失败算失败，取消跳过不是失败，终态不可变。
- CJ135 公共 happens-before：前驱→后继、父回调→子图、子图→父后继、终态发布→成功观察终态；无依赖共享数据竞争由调用方负责。
- CJ136 保留 job_graph_builder、job_graph、job_context、job_run、scheduler 核心类型；不新增重复运行时。
- CJ137 保持 execution、async、jobs、async_jobs Target 边界，Integration 组合，不提前拆细 Target。
- CJ138 Gneiss 在基础 Jobs 验收后即可迁移，不等待高级能力；Run Binding 与算法扩展按需接入。
- CJ139 先实际源码审计、行为基线测试，再重构及 Benchmark；不一次性改造所有模块。
- CJ140 分阶段发布及独立验收；基础驱动、Binding/Algorithms、Execution 扩展、Dynamic/Lane/Multi-domain 分期。

阶段 A–F 的目标与候选拼写保留在下文，当前实现见 [Jobs 参考](../reference/jobs.md)，验收见[专项复验](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/2026-12-15-jobs-verification.md)。

## v0.40 已确认决议：Multi Executor Graph

- CJ106 Multi Executor Graph 保持 CPU DAG：节点同步、无异常、不挂起、不阻塞等待其他节点。
- CJ107 Domain、Executor、Lane 分离：执行位置、执行机会、资源分配分别表达。
- CJ108 Graph 局部 Domain Identity：不引入全局 Registry、GUID 或领域枚举。
- CJ109 提交时绑定 Executor：静态 Graph 不长期依赖具体宿主执行设施。
- CJ110 Required / Preferred Affinity：区分必须通过指定执行域与允许合法协助。
- CJ111 优先 Domain-level Affinity：首版不重复存储每节点完整执行位置描述。
- CJ112 保留默认单执行域：普通 Graph 不要求显式声明 Domain。
- CJ113 Run Binding 与 Domain Binding 分离：计算参数与执行资源分别管理。
- CJ114 复用现有 Scheduler：不新增第二套 Multi Executor Jobs 系统。
- CJ115 多 Domain 共享 Run State：依赖、失败、取消及完成统一管理。
- CJ116 静态多域接纳先于执行：所有必要执行域接纳成功后才允许节点开始。
- CJ117 接纳失败归还许可：不发布半接纳 Graph，不阻塞等待接纳容量。
- CJ118 兼容两种自动驱动后端：一次性 Permit 与 Persistent Driver 共享执行核心。
- CJ119 区分 DAG 环与运行时等待环：Graph 无环不代表阻塞等待安全。
- CJ120 首版限制多域阻塞等待：优先 Async Completion，禁止不安全的 wait/help_until。
- CJ121 Pump 与 Inline 遵守 Affinity：不静默绕过 Required Domain。
- CJ122 Web 共享执行语义：由宿主推进必要执行域，不模拟阻塞等待。
- CJ123 Dynamic Subgraph 显式域映射：默认继承父节点 Domain，不任意引入新 Executor。
- CJ124 跨域统一失败与取消：不因执行位置不同改变节点终态规则。
- CJ125 Completion 不隐式绑定 Main：保留既有完成回调契约，使用 Async 显式恢复。
- CJ126 多域能力不替代 Frame Scheduler：Gneiss 保留领域阶段、事务与发布控制。
- CJ127 独立实施及验收：Multi Executor Graph 不作为首版迁移前提。

### 候选 API 与执行模型（与现行实现逐项核对）
`job_domain_id` 为图局部编号；`job_domain_options{affinity}`、`builder.add_domain(options)`、`builder.add(job,domain)`、`job_domain_bindings::bind(domain,executor)`、`submit(graph,binding,options)` 为候选。默认域保留旧调用。Required 表示经指定执行入口，不等于固定物理线程；Preferred 仅允许合法协助。绑定在 Run 内固定，借用执行器须保活至相关驱动排空。同一 Executor 可绑定多个域。跨域后继就绪时发布到对应队列，保证前驱写入可见。

静态接纳先验证域、分配状态、非阻塞取得全部必要许可，再发布；失败归还全部已取得许可。一次性与持续驱动可选。首版多域 wait/help_until 禁止；pump 只执行允许协助的节点；普通 execute_inline 拒绝 Required 域，不能隐式降级。Web 宿主推进所有必要队列，不能承诺当前帧完成。子图默认继承父域，多域子图显式映射局部编号至父 Run 已绑定域，不新增 Executor。完成回调锁外执行，已完成时在登记线程立即调用，不保证 Main。

### 实施与验收
ME0 内部耦合审计；ME1 局部域；ME2 提交绑定；ME3 多域就绪队列；ME4 全域接纳；ME5 Affinity；ME6 等待及协助限制；ME7 动态域映射（依赖动态子图）；ME8 Native/Web 验收。测试缺失/重复/非法绑定、跨域内存可见性、Required/Preferred、接纳失败无节点启动及许可归还、取消/关闭竞争、同 Executor 多域、Inline 拒绝、子图映射、完成回调线程及排空。均非首版迁移门禁。

## v0.39 已确认决议：Executor Permit / Driver 与 Lane

- CJ71 保留一次性 Continuation Permit：用于 Async 恢复、Timer、IO Completion 等单次未来投递。
- CJ72 持续 Driver 为通用 Execution 扩展：多轮有限工作推进，不限于 Jobs。
- CJ73 单轮次约束：每 Slot 最多一个排队或运行轮次，不提供无限投递权。
- CJ74 持久 Callback：优先研究 idle/again/stop，避免每轮重建 Callable。
- CJ75 合并唤醒：Idle/Queued/Running 转换同步，Running 收到唤醒须记录，不能丢失。
- CJ76 有限批次重新排队：不长期占用 Worker，不承诺抢占或硬延迟。
- CJ77 Close/Drain：关闭拒绝新许可，已有 Driver 可推进；未释放 Idle Slot 仍计入排空。
- CJ78 停止与取消分离：先完成业务清理，不以 Driver Stop 代替 Graph Cancellation。
- CJ79 Scheduler 级共享 Driver：优先评估全局 Slot 上限与每 Run 上限，不能静默改变 max_pumps。
- CJ80 动态工作许可成本：共享 Driver 降低预留成本，仍检查内存、节点容量、取消及合法性。
- CJ81 开放第三方 Permit：优先类型化工厂及受控擦除，明确构造失败、所有权和关闭保证，不公开无约束 Token。
- CJ82 Executor 契约测试：验证接纳、单次消费、寿命、关闭及排空，不仅检查签名。
- CJ83 可选 Driver 扩展：保持 executor_ref 最小契约，不强制所有 Executor 支持 Driver。
- CJ84 兼容自动驱动后端：一次性与持续驱动共享 Graph Core，明确不同接纳能力。
- CJ85 独立原型及验收：竞争、关闭、长链、动态工作、混合负载；不阻塞基础 Jobs。
- CJ86 Logical Executor Lane：共享物理资源，不默认独立线程。
- CJ87 Lane 优先于 Work Item Priority：选择 Executor 表达类别，保持基础接口简洁。
- CJ88 共享资源控制调度：普通 FIFO Adapter 不承诺重排底层任务。
- CJ89 扩展现有 Executor：不默认新增第二套 Thread Pool。
- CJ90 调度与物理驱动分离：Thread Pool 与 Manual Executor 共享 Lane 逻辑。
- CJ91 容量与并发分离：Queue Capacity 不等于 Max Concurrency。
- CJ92 分层容量：首版独立容量，未来共享及保留容量；已取得许可不可强制收回。
- CJ93 加权公平：首版 Weighted Round Robin，严格 Priority 后续评估。
- CJ94 Weight 非 CPU 时间：仅表示调度机会相对权重。
- CJ95 并发限制非 Worker Reservation：物理隔离独立评估。
- CJ96 Permit 绑定 Lane：预留时确定目标，不隐式迁移。
- CJ97 Async 复用恢复契约：不新增 Lane 继承系统，显式 schedule_on 切换。
- CJ98 Driver 遵守 Lane：Idle/Queued 不占运行并发，Running 占用；每轮重新选择。
- CJ99 接纳与优先级分离：Continuation 不自动享有绝对优先权。
- CJ100 Graph 与 Lane Priority 分层：Execution 不理解 Graph 内部优先级。
- CJ101 外部 Pump 计费：Lane 并发上限只约束经 Lane 执行的 Work Item，不自动限制外部 Job 协助；不得绕过强亲和性。
- CJ102 动态配置非抢占：降低并发不终止在途工作，停止新启动直至符合上限。
- CJ103 不提供无限 Pause：首版 Weight 与并发上限为正，保留必要推进机会。
- CJ104 所有权与关闭：底层拥有 Lane State，借用地址稳定，独立关闭及排空，Pool Close 关闭全部 Lane。
- CJ105 独立实施验收：Lane 非 Gneiss 首版迁移前提，测量排队延迟、吞吐及公平性。

### 候选 API 与实现边界（与现行实现逐项核对）

`driver_action { idle, again, stop }`、`reserve_driver(callback)`、`request_schedule()` 为候选；Idle/Queued/Running/Released 状态机需保证唤醒合并、回调退出后才释放状态，关闭期间兑现既有许可。一次性 permit 保持单次消费。第三方 `make_continuation_permit(reservation)` 候选工厂须明确分配失败及 reservation 释放责任。可选 `driver_executor_ref` 不改变基础协议。

Scheduler 级共享 Driver 候选配置 `batch_size/max_driver_slots/max_pumps_per_run`；旧 max_pumps 为每 Run 限制。动态接纳可继续使用一次性预留后端，持续后端不免除其他接纳检查。

Lane 候选 `executor_lane_options{queue_capacity, continuation_capacity, max_concurrency, weight}`；`thread_pool::create_lane` 与 Manual Executor 等价入口，默认 Lane 保留旧用法。Lane 地址稳定、移动和销毁 API 待定。持续 Driver 容量独立；普通、续体及 Driver 的具体队列选择待源码验证。首版独立容量、正权重与并发上限；动态 Weight/并发、共享容量、严格优先级、物理隔离后续评估。

### 实施与验收

先核对 Queue/Permit/Worker 实现；第三方工厂及契约测试、持续 Driver 状态机、Manual/Pool 支持、Jobs 共享 Driver 分阶段实施。Lane 独立接纳、并发限制、加权选择、许可/Driver/关闭、Manual 驱动依次验收。覆盖丢失唤醒、单轮次、关闭竞争、Idle 许可、回调寿命、长链预留数量、动态工作、容量隔离、空 Lane、外部 Pump 计费、Web 有限轮询、混合负载 P95/P99 排队延迟与吞吐。均非基础静态 Jobs 的前置条件。尚未核对内部实现或编译测试。

本文件为独立基础库设计归档，版本号随 Gneiss 文档包，不代表 Caors 发布版本。无 Gneiss、ECS、Frame 或 Renderer 依赖。基线 commit `17b41c6e04be28e286e8517363c13ac6a88793eb`；已核对公共 graph.h、scheduler.h、executor_ref.h、manual_executor.h、thread_pool.h、serial_executor.h，内部实现尚未核对，未编译。

## 已确认决议

- CJ01 保留 job_graph、job_run、scheduler 三个核心类型，不新增完整公共 Runner/Driver 体系。
- CJ02 共享节点执行、依赖、失败传播、取消及 Scratch 核心。
- CJ03 Executor-driven 与 Manual-driven 为基础模式；Inline 建立在独占手动执行之上。
- CJ04 显式 manual_drive Tag 构造无 Executor Scheduler。
- CJ05 支持 pump(run,budget)，验证归属；保留跨活动图公平 pump(budget)。
- CJ06 execute_inline(graph) 自由函数在调用线程独占执行至终态，不依赖外部推进。
- CJ07 等待与执行分离；不强制开放 Web wait/help_until。
- CJ08 自动驱动才预留 Executor 续体；所有模式仍检查 Busy、关闭、分配等接纳条件。
- CJ09 保留同一 Graph 单次并发运行限制；Callable 可有可变状态。
- CJ10 首版禁止 Job 内嵌套驱动；子图重入、取消及 Scratch 独立评估。
- CJ11 时间预算为软预算，仅节点边界检查，不承诺抢占。
- CJ12 各驱动共享 Close、Cancel、Completion、Drain 语义；终态不必等于 Scheduler 排空。
- CJ13 Caors 独立测试及 Benchmark，覆盖 Native 和单线程 Web。
- CJ14 Execution 提供执行机会，Async 管理挂起及生命周期，Jobs 管理同步 CPU DAG。
- CJ15 Manual Executor 推进 Work Item，Manual Jobs Scheduler 推进 Graph Node，两者并存。
- CJ16 Manual Jobs 直接推进 Graph Core，不通过内部 Executor 模拟。
- CJ17 Async 与 Jobs 可通过 executor_ref 共享物理线程池，宿主决定配置。
- CJ18 保持 executor_ref 最小契约，不强制增加优先级、Affinity、阻塞查询。
- CJ19 Executor Lane 为候选扩展，逻辑队列共享物理 Worker，非首版要求。
- CJ20 优先级不承诺抢占；任务粒度、接纳、公平及资源配置控制延迟。
- CJ21 Graph Priority 与 Executor Priority 分离，不引入互不兼容优先级体系。
- CJ22 多 Executor Graph 保持同步 noexcept 节点，不成为第二套 Async Runtime。
- CJ23 多 Executor Graph 优先评估提交时逻辑域绑定实际 Executor。
- CJ24 执行位置约束不得隐式绕过；未来明确 Pump/Help/Inline 合法范围。
- CJ25 第三方 Executor Permit 公共构造、接纳及寿命独立审查。
- CJ26 首版共享资源，按测量扩展；Lane、Priority、多 Executor Graph 非首版前提。
- CJ27 拓扑、Callable、Run Binding 分离；运行参数独立于静态图。
- CJ28 优先 Run Binding 而非独立 Graph Template，不新增第二套执行机制。
- CJ29 类型化 Binding 公共接口，内部允许擦除，不暴露无检查 void*，不依赖 Meta。
- CJ30 保留非模板执行核心，按需提供类型化 Builder/Facade。
- CJ31 默认拥有参数对象，显式借用；不隐式保活参数内部引用，支持 move-only。
- CJ32 默认只读 Binding；可变访问显式授权，浅 const 不保证无竞争。
- CJ33 Run Binding 不解除 Graph Busy 限制；首版同图不并发。
- CJ34 Reentrant Graph 独立扩展，显式授权，不由 const/Traits 推断线程安全。
- CJ35 每次提交独立 Run Identity；不重置已有共享 job_run，内部存储复用须满足寿命。
- CJ36 静态 System Plan 与动态 Job Graph 分离；按需重建、固定 Worker Node 或形状缓存。
- CJ37 Inline/Manual/Executor-driven 共享 Binding 类型、寿命及接纳契约。
- CJ38 执行前完成接纳检查；明确 move-only 参数失败所有权，可能抛出的移动不承诺原值不变。
- CJ39 Benchmark 测量构建、提交、绑定、Run 初始化及执行成本，不提前实现复杂缓存。

## v0.38 已确认决议：Dynamic Graph 与 Parallel Algorithms

- CJ40 静态 Graph 保持不可变；动态节点只属于本次 Run，不修改共享拓扑。
- CJ41 优先 Structured Subgraph；禁止任意修改正在执行的父图依赖。
- CJ42 Non-blocking Joined：父回调返回释放 Worker，逻辑完成等待子图终态。
- CJ43 区分回调返回与节点完成；Joining 不保留 C++ 局部变量。
- CJ44 Dynamic Job 不成为 Coroutine；后续计算使用明确 Continuation Node。
- CJ45 优先复用 Graph Builder，研究 spawn_joined(job_graph)，专用 Builder 按需评估。
- CJ46 子图归父 Run；首版不公开独立子 job_run，不默认 Detached。
- CJ47 子图失败传播至父节点，独立分支继续，依赖后继跳过。
- CJ48 父 Run 取消传播；取消与动态接纳线性化，等待在途节点退出。
- CJ49 Scratch 不随 Joining 延长；父回调返回后失效，子节点独立 Scratch。
- CJ50 动态接纳独立失败边界；优先动态申请资源及 Executor Permit，不发布半构建子图。
- CJ51 动态工作资源限制：活跃节点、累计节点、嵌套深度，配置待实现。
- CJ52 持续 Driver Permit 独立评估，保持关闭保证。
- CJ53 Dynamic Parallel Algorithms 复用 Joined Subgraph。
- CJ54 Dynamic Graph 非首版接入前提；先静态驱动与 Run Binding。
- CJ55 Parallel Algorithms 建立在 Jobs 上，复用 Graph/Run/Scheduler/取消/完成。
- CJ56 固定连续分块基线；Partition、Distribution、Scheduling 分离，不固定 Worker。
- CJ57 Chunk-per-node 基础实现；固定 Worker Node 与动态领取按测量优化，考虑 Pump 粒度。
- CJ58 显式 Grain 与自动分块并存；轻量 Partitioner，不强制扩展 executor_ref。
- CJ59 算法构建与提交便利接口分离，支持静态组合。
- CJ60 轻量 Fragment Entry/Exit 或等价节点集合，避免复杂公共类型体系。
- CJ61 算法复用 Inline/Manual/Executor-driven，不另设平台策略。
- CJ62 Reduce 固定分块及块序合并；不保证跨 Grain、浮点环境或串行 Fold 一致。
- CJ63 Reduce 与 Fold 分离；调用方保证运算适合分组，不以 Traits 推断数学性质。
- CJ64 Tree Reduction 显式扩展，不静默改变归约顺序。
- CJ65 保留低成本输出引用；明确寿命及取消竞争，不自动回滚。
- CJ66 明确构建/执行错误边界，审查分配异常、接纳失败与 noexcept 节点。
- CJ67 Block-oriented Parallel For 提供 job_context、块范围及 Scratch，块内取消由调用方负责。
- CJ68 优先 Transform、Scan、Transform Reduce；Sort 后续评估。
- CJ69 Joined Algorithms 优先自由函数，复用 spawn_joined，不膨胀 job_context。
- CJ70 独立测试及 Benchmark：分块、组合、取消、失败、归约顺序、分配错误、驱动模式。

### Dynamic Graph 目标契约
静态 A→E 中 A 接纳子图 B/C/D，父回调返回后进入 Joining，子图终态后才释放 E；失败使 E 跳过，独立分支继续。子图不恢复父调用栈；后续计算显式节点。候选 `ctx.spawn_joined(graph)` 返回接纳结果而非独立 Run。子图内部 DAG 复用 Builder；不允许跨父图任意加边。动态接纳先验证、分配、预留许可再发布，失败由父节点处理（例如 ctx.fail），不回滚已执行工作。取消先发生则拒绝接纳，已接纳工作纳入取消及排空。父 Scratch 和局部引用不得逃逸。限制候选 `max_live_nodes/max_total_nodes/max_depth`。现有一次性许可的动态申请可能因关闭或容量失败；持续许可尚未确定，不假定已有支持。Manual/Inline 不需 Executor 许可。首版不依赖动态扩展。

### Parallel Algorithms 目标契约
基线 [parallel.h](https://github.com/synchronized/caors-core/blob/17b41c6e04be28e286e8517363c13ac6a88793eb/include/caors/jobs/parallel.h) 已核对：现有 parallel_for/for_each/reduce 构建静态图后 submit；固定 grain>0，连续分块，const F 共享，循环协作取消；reduce 块内左折叠、块间按编号与 initial 合并，末节点写 output。const F 不保证线程安全；输入输出须保活至终态。当前 make_shared、Builder 等可能抛分配异常，result 返回类型不代表全部异常已转换；动态 noexcept 回调内须建立安全错误边界。

候选 API（非现有）：`fixed_grain`、`fixed_partitions`、`auto_partition{concurrency_hint,min_grain}`；`add_parallel_for`、`add_parallel_for_blocks`、`add_parallel_reduce`；`job_fragment{entry,exit}`（可用真实同步节点或节点集合）；`parallel_for_blocks(s,count,grain,fn)` 的 fn 接收 job_context 与半开 index_range；`make_parallel_for_graph` 可供 execute_inline 使用；`parallel_for_joined(ctx,...)` 等自由函数复用结构化子图。自动分块提示不保证空闲 Worker；固定 Worker 循环可能削弱软预算。Transform 明确长度、重叠、原位规则及部分写入；Scan 区分 inclusive/exclusive，局部前缀→块总量→块偏移→修正。Tree Reduce 需显式选择；固定顺序不保证跨平台逐位一致。取消可能与最终 output 赋值竞争，领域强保证使用私有候选并在成功终态后提交。

### 验收增量（未执行）
动态子图：父返回与逻辑完成、失败传播、取消/接纳竞争、关闭/容量失败、Scratch 寿命、资源上限、各驱动一致规则。并行算法：空输入、非法 grain、尾块、组合入口出口、块内取消、输出竞争、固定归约顺序、分配故障、Native/Web、构建与调度成本 Benchmark。动态扩展与高级算法不阻塞 Gneiss 首版。

## API 草案（非现有 API）
```cpp
struct manual_drive_t {};
inline constexpr manual_drive_t manual_drive{};
// scheduler 增加 explicit scheduler(manual_drive_t);
// result<size_t, job_error> pump(const job_run&, size_t budget);
result<job_status, job_error> execute_inline(const job_graph&);
// 类型化外观候选：job_graph_builder_for<Binding>
// add([](job_context&, const Binding&) noexcept {...});
// submit(graph, binding); execute_inline(graph, binding);
// std::ref / std::cref 显式借用，具体签名待验证。
```
现有 executor-driven 构造、submit、pump、help_until、job_run 接口保留。Inline 使用私有独占运行，不以无限轮询其他图模拟完成。Manual 不需要 Executor；异步观察者自身仍可能需要续体许可。接纳失败与节点终态分离。Binding 的构造、接管、释放时点及失败保证须在 API 定稿时明确；先完成可失败的预留，再接管可安全移动的参数。参数只读不意味着所指对象只读。

## 内部执行模型
Graph Data 保存拓扑和 Callable；Run State 保存独立 Binding、依赖计数、Ready Queue、节点状态、取消及完成；Scheduler State 管理接纳、活动图和驱动。统一 Claim → Context/Scratch → 锁外调用 → Finalize → 后继传播 → 终态 → 锁外通知。前驱写入对后继可见；失败跳过依赖后继，独立分支继续；取消等待在途节点退出。驱动一致指规则一致，不承诺并行顺序或取消时机一致。Busy 释放、回调与排空遵守 CJ128–CJ130，具体实现须审计。Graph Callable 可能共享可变捕获，独立 Binding 不足以证明可重入。

## Execution 边界
Manual Executor 推进通用 Work Item，Manual Jobs 推进节点；自动轮次可包含多个节点。共享线程池通过现有 executor_ref 实现，长同步工作不可抢占。Lane、Graph Priority、多 Executor、第三方 Permit 按已确认专题分阶段扩展，具体 API 待定；Required Affinity 不可被协助执行绕过。现有 continuation_permit 私有构造限制独立第三方实现，待专项审查。

## 实施与验收
J0 审计内部 Run/Scheduler、许可、Busy、Scratch、完成及 Drain；J1 Manual；J2 Inline；J3 Targeted Pump；J4 跨平台验证；随后类型化 Binding 原型。测试空图、环、失败传播、取消竞争、同图跨驱动 Busy、归属错误、无 Executor 许可、接纳失败不执行节点、关闭排空、禁止嵌套驱动、独立 Run Identity、Owned/Borrowed/move-only Binding、参数类型错误及寿命。Benchmark 比较普通同步函数、Inline、Manual、Executor-driven、重复构建与复用，测量分配及初始化成本。Native 与单线程 wasm32 均验收。未测量前不承诺性能收益。

## 尚未决定
CJ01–CJ140 的架构方向已确认；具体公共签名、Binding 失败所有权、第三方 Permit 工厂、Driver/Lane 实现、Reentrant Graph 及性能参数仍待定稿与验证。确认方向不代表已实施。

## 基线来源
- [graph.h](https://github.com/synchronized/caors-core/blob/17b41c6e04be28e286e8517363c13ac6a88793eb/include/caors/jobs/graph.h)
- [scheduler.h](https://github.com/synchronized/caors-core/blob/17b41c6e04be28e286e8517363c13ac6a88793eb/include/caors/jobs/scheduler.h)
- [Jobs reference](https://github.com/synchronized/caors-core/blob/17b41c6e04be28e286e8517363c13ac6a88793eb/docs/reference/jobs.md)
