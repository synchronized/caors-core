<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-000 · Caors Jobs 源码审计

**判断：可以进入 JOB-001，限于建立行为测试基线。** 静态图的两条驱动路径已共用节点执行和依赖传播。最值得优先验证的是：接纳失败是否完全回收、完成回调能否立即重提同图、旧投递是否可能干扰新 Run，以及历史句柄是否延长 Callable 寿命。前三项直接关系到能否安全拆分执行核心；最后一项已有明确的存储差距。

本机 Windows Debug 的 Jobs 套件通过，Execution 的线程池分配失败用例可重复异常退出。应作为 JOB-001 的首项调查，在查明前不能把现有自动驱动的整体回归记为通过，也不宜开始 JOB-002 重构。复现命令和退出码见下文。

## 基线与范围

- 开工时主检出在 `main`，HEAD 和本地 `origin/main` 均为 `2eb59bee7dd173680b9d712e7d2f4feae54ada1e`。仅有两份输入文档未跟踪，无已暂存修改。另一工作树 `.worktrees/v0.10-foundation` 在 `433137ae`，工作区干净，未参与审计。
- `v0.10.0^{commit}` 为 `17b41c6e04be28e286e8517363c13ac6a88793eb`。从该标签到开工 HEAD，`git diff --name-only v0.10.0..2eb59bee` 仅列出 8 份发布记录和索引文档。当前工程版本仍为 0.10.0（`cmake/caors_version.cmake:5`）。下列生产、测试及 CMake 行号对上述两个快照均有效。
- 按委托，先从开工 HEAD 建立本地 `docs/jobs-v041-audit`，提交 `1ad210c4bf9070d6d846198aa8981d80bfee7e67` 只收录两份原始输入。设计文档版本 0.41 与软件版本独立。[设计 CJ01–CJ140](../plans/jobs/caors-jobs-design-v0.41.md) · [实施计划 JOB-000/001](../plans/jobs/caors-jobs-implementation-plan-v0.41.md)
- 全库路线图仍记录 v0.10.0 已发布、M09 等待 Gneiss 实际接入，调度议题指向 Foundation。实施计划第 19–28 行把 v0.11 等列为候选。本次判定只授权进入基线测试，不构成版本排期或 Gneiss 验收。[路线图](../roadmap.md)

## 实际入口和构建目标

下文用 **S** 表示 [src/caors/jobs/scheduler.cpp](../../src/caors/jobs/scheduler.cpp)，**G** 表示 [include/caors/jobs/graph.h](../../include/caors/jobs/graph.h)，**H** 表示 [include/caors/jobs/scheduler.h](../../include/caors/jobs/scheduler.h)，**Q** 表示 [src/caors/execution/bounded_queue.cpp](../../src/caors/execution/bounded_queue.cpp)，**E** 表示 [include/caors/execution/executor_ref.h](../../include/caors/execution/executor_ref.h)，**T** 表示 [tests/jobs/scheduler/scheduler_test.cpp](../../tests/jobs/scheduler/scheduler_test.cpp)。例如 S:212 是该文件的 `run_state::finish`。

| 边界 | 实现与接口 | 测试与构建 |
|---|---|---|
| Jobs | G:30–76、H:13–55；Builder、Context、Run 和 Scheduler 的实现集中于 S:246–443。`include/caors/jobs/parallel.h:24,42,52` 的 for、for_each、reduce 复用 Scheduler。 | `caors::jobs`。T:25–末尾编入 `caors_jobs_scheduler_test`，CTest 名 `caors.jobs.scheduler`。 |
| Execution | E:47–123 定义一次性许可和借用的 executor_ref；Q:22–86,113–146,224–278 实现队列。`src/caors/execution/manual_executor.cpp:20,30–38` 预留和轮询，`thread_pool.cpp:85,135,145` 的 worker、预留和 join，`serial_executor.cpp:19` 委托串行队列。三个后端路径均在 `src/caors/execution/`。 | `caors::execution`。见 `tests/execution/manual_executor/manual_executor_test.cpp:74,91,172`、`tests/execution/serial_executor/serial_executor_test.cpp:53,80`、`tests/execution/thread_pool/thread_pool_test.cpp:22,57,88`。三个独立测试目标见下方命令。 |
| Async Jobs Integration | `include/caors/integration/await_job.h:11–20` 唯一适配函数 `await_job`；操作与生产者见 `include/caors/async/completion.h:19–21,28–43,91–103`，等待者恢复许可见 `include/caors/async/runtime.h:367–390`。 | `caors::async_jobs`。T:35,314 覆盖恢复及撤回；`tests/async/runtime/runtime_test.cpp:47,224,329` 检查 Async 自身的接纳和排空。`tests/installed_package/components/CMakeLists.txt:15–24,34–35` 将 `jobs.cpp`、`async_jobs.cpp` 分别构建为 `jobs_test`、`async_jobs_test`，CTest 为 `caors.component.jobs`、`caors.component.async_jobs`。 |

`src/CMakeLists.txt:4–7,22–39` 将实际 .cpp 编入物理库 `caors`。`caors_add_component` 在同文件 88–94 行生成 INTERFACE target、别名及导出；105–108 行声明 Execution → Core/Platform，Async → Execution，Jobs → Execution，Async Jobs → Async + Jobs。箭头表示前者依赖后者。原生模块测试由 `tests/CMakeLists.txt:55–81,105–119,169` 按目录生成并链接聚合库，因此还需独立组件消费测试验证导出边界。Web 将 T 直接编入 `caors_web_protocol_test`（`tests/web/CMakeLists.txt:8,30,39`），浏览器入口另见 `tests/web/browser_smoke.cpp:109`。

## 对象、所有权与执行时序

| 对象 | 持有者、状态 | 生命周期与释放点 |
|---|---|---|
| `graph_data`（S:33–39） | 拥有 move-only `job_function` 数组、邻接表、初始入度、拓扑层及原子 Busy。Builder 校验空 callable、分层计数检测环，成功才移入 jobs 和 edges（G:47–76；S:246–290）。 | `job_graph` 的副本共享 data，每次 Run 再强持有它（G:55–56；S:59–61,81–83）。Busy 只控制调用权，清零不会销毁捕获。 |
| `run_state`（S:52–94） | 强持 Scheduler 和 Graph。每次 submit 新建，复制入度，拥有各节点 taken、batch 映射、成员、已解析节点队列、可投递批次、逐批许可和完成回调。运行/剩余/在途批次计数、失败标记与状态由 owner 的 mutex 保护；取消位为原子。 | `job_run` 副本、Scheduler 活动表、已投递工作分别保活（H:15–32；S:182,363,379）。finish 取走回调和剩余许可、移出活动表；历史句柄仍持有 Graph、Scheduler 和各工作数组（S:81–94,212–241）。 |
| `scheduler_state`（S:40–51） | Scheduler 强持 state（H:35–55）；state **借用** Executor，拥有 budget、每 Run 的 max_pumps、一把跨 Run 的 mutex、CV、活动表、轮换游标、deliveries、关闭位（E:85–97）。 | 活动表与 Run 的相互持有由 finish 的 erase 解开（S:239–241）。句柄存活不阻塞 drained；Scheduler 外壳析构要求已排空（S:348–350,394–397）。Executor 及其适配代码由宿主保活，尤其要活过所有未兑现许可与投递。 |

1. **静态接纳和线性化点。** `submit` 先验 Graph 和本 Scheduler 的 closed、Graph 的 busy（S:352–362），构造 Run、分批并按批数预留许可（S:59–79,363–374）。每层批宽取 `min(batch_size, ceil(层节点数/max_pumps))`，长链每层一个批次；max_pumps 限每个 Run 同时在途的轮数，不限制整图预留数。再次持 Scheduler 锁检查关闭，插入活动表，再以 Graph 的 `busy.exchange(true)` 竞争执行权；失败撤回插入，锁释放后临时 Run 析构归还已得许可。不同 Scheduler 的 mutex 不共享，原子 exchange 才是跨 Scheduler 的仲裁点。成功发布后才调用 finish、dispatch；worker 可能早于 submit 返回开始工作（S:375–388,182–209）。空图零批次，无需 Executor 许可，经过同一接纳流程同步成功；关闭的 Scheduler 仍拒绝（S:276–290,357–359,364–366,386）。
2. **图就绪、认领与执行。** `make_ready` 把节点加入 resolved_nodes；批内所有成员已就绪或确定跳过并仍有可用节点，批次才进入 posted（S:96–107,122–137）。自动 `dispatch` 锁内取出该批许可、增加 deliveries/active_pumps，锁外兑现；工作项优先认领本批，必要时转取同 Run 其他节点，每轮至多 budget 个（S:165–209）。宿主 `pump(budget)` 锁内轮换 runs，凭 `available/take_next/take` 标记 taken 并计 running，锁外同样进入 `execute`；其预算按实际执行节点计数（S:108–121,398–425）。队列的一个 Work Item 可以运行多个节点。
3. **依赖、失败与内存可见性。** `execute` 锁外调用 Callable，离开 Context/Scratch 作用域后才拿 owner mutex，减 running/remaining、记录失败或递减后继入度（S:139–162）。失败沿真实边迭代跳过所有后代，taken 去重；无依赖的分支仍可运行。前驱写 → 锁内发布后继 → 同一 mutex 下认领 → 后继读，构成静态依赖的 happens-before；不同前驱之间的独立写仍由调用方保证安全（S:109–159,189–196,406–420；T:114,454）。没有 Joined 父子协议。
4. **Scratch。** `job_context::scratch_resource` 首次使用时才在当前线程的 Jobs 专用 thread_local arena 上建立节点的 `arena_scope`；Context 借用本次 node_execution 与取消位（S:29–32,139–148,292–301；G:30–45）。scope 析构 rewind 到标记（`src/caors/memory/arena_resource.cpp:235–240`）。用户须在返回前销毁临时对象。T:176–245 检查成功、失败、取消及轮询另一 Executor 时的嵌套标记；T:426 检查双 worker 隔离。
5. **Queue 与 Permit。** E:47–82 的 move-only 许可持不拥有的 token 和 finish 函数，投递或 reset 单次消费。Q:22–38,47–86 分开维护普通与续体空闲席位，预留时便计入 outstanding；串行后端再预留其底层许可。固定容量满返回 full，允许增长时申请稳定地址块，异常开启时可将该块的 bad_alloc 转为 out_of_memory（Q:89–111）。已预留的 publish 不重新检查 closed；放弃时回收，兑现时挂入 FIFO 或串行 turn（Q:113–157）。Scheduler 全程通过续体席位驱动；普通队列容量为零的测试也可完成图（T:35–65）。真实队列、许可和用户选择的 Executor 均可保留供自动后端复用。
6. **取消与终态。** `request_cancel` 锁内检查终态并 exchange 取消位，锁外尝试 finish（S:307–315）；新的认领取决于 `available`，已认领节点仍会进入 Callable，可通过 `stop_requested` 协作退出。取消路径无需把每个待执行节点逐一变成显式状态。finish 在 running 为零且 remaining 为零或已取消时，选择已记录失败优先、其次取消、否则成功；首次终态后再次进入立即返回（S:108–115,148–161,218–229）。T:359,387 分别固定在途退出和失败/取消竞争。
7. **Busy、通知与旧驱动。** finish 在同一临界区先写 status 再清 Graph Busy（S:218–230）。公共 status/ready/wait 和登记完成回调通过同一把旧 Run 的锁观察，因此观察者看到终态时 Busy 已释放；这不保证重提一定成功，其他提交仍可先取得 Busy 或占满许可。旧工作项捕获原 Run；旧 finish 再入时先判终态，清理按 Run 身份 erase，不能再次清除新 Run 的 Busy（S:182–205,219,227,240）。这是静态推断，需回调重提加旧投递试验。
8. **Completion、Drain 和 Stop。** finish 锁外清剩余许可、在 job_guard 下交付已登记回调、销毁回调，然后移除 Run（S:228–241）。晚登记已终态的回调在登记线程锁外同步调用，此分支未另建 job_guard（S:324–337）。所以终态可先于回调返回；旧工作项甚至可能尚在队列。Scheduler drained 的谓词是活动表空且 deliveries 为零，与 closed 独立；不能据此证明 Executor stopped、所有晚登记回调退出或用户已释放所有句柄（S:198–206,390–397；Q:200–216）。Executor 的关闭与 outstanding/polling 决定其自身排空；thread_pool 的 join 是另一操作（`src/caors/execution/thread_pool.cpp:145`）。`await_job` 只是生产者向 Async 发布结果；尚需挂起的等待者在自己的 Executor 上预留恢复许可，撤回观察不取消图（Integration: `await_job.h:11–20`；Async: `runtime.h:367–390`；T:53–69,314–331）。

## 与目标契约的差距

“已满足”限于所引代码或已有用例的范围；“部分”列出仍缺的入口或证据；“冲突”表示现状与目标存在具体差异。阶段门禁与软件版本是过程决议，不能用一次通过的测试代替。

| 契约 | 判定 | 源码依据与后续动作 |
|---|---|---|
| CJ01 核心类型 | 已满足 | G:52、H:16,35 已有 Graph、Run、Scheduler。保留。 |
| CJ02 统一节点核心 | 部分 | 自动/宿主路径共用 S:109,139；S:165,198–205,420–422 仍把执行后的推进接回自动 dispatch。抽出与驱动无关的执行步骤。 |
| CJ03 基础驱动 | 部分 | H:38,50；S:352–387,398。已有 Executor 驱动和外部协助；缺无 Executor 模式及其独占 Inline。 |
| CJ04 manual_drive | 待新增 | H:37–42 唯一公开构造需要 executor_ref。 |
| CJ05 定向及公平 pump | 部分 | S:398–425 跨图轮换；S:427–435 校验了 help_until 的归属，但内部 pump(1) 可推进其他图。缺定向入口。 |
| CJ06 execute_inline | 待新增 | G:47–77、H:34–55 无此入口；S:386–387 提交会尝试自动投递。 |
| CJ07 等待与执行 | 已满足现有路径 | S:19–26,316–323,427–441；wait 只等，help_until 可协助，Web、节点内与执行器回调禁止阻塞。T:303–307。 |
| CJ08 仅自动模式预留 | 部分 | S:363–374 非空图总按批预留；新增后端须复用 Busy/关闭检查而绕开 Executor 预留。 |
| CJ09 同图互斥 | 已满足，需竞争验证 | G:51–56；S:360,380,227；T:52 已查同 Scheduler。补跨 Scheduler、同图副本与重提。 |
| CJ10 节点内嵌套驱动 | 部分，有边界冲突 | S:19–26,142,399,430 阻断 Jobs pump/阻塞等待；T:199–207 主动 poll 另一 Executor 能执行另一图。需区分禁止嵌套 Jobs API 与禁止一切间接驱动，后者会改变现有用法。 |
| CJ11 软时间预算 | 部分 | H:49–50 和 S:186–197,398–425 是节点数预算；`manual_executor::poll_for` 的 Q:266–275 在工作项边界查时间。缺 Jobs 节点边界的时间预算，均无抢占。 |
| CJ12 关闭/取消/完成/排空 | 部分 | S:212–241,307–315,390–397 已区分终态与 drain；Manual/Inline 的一致性尚不能验证。 |
| CJ13 独立测试及 Benchmark | 部分 | T:25,358–359；Web CMake:8,30,39。已有原生、Web 测试入口和 `benchmarks/foundation_bench.cpp:65–96` 的自动作业图基准；缺 JOB-008 的三驱动对照。 |
| CJ128 Busy 与终态 | 已满足可见顺序，待强化 | S:218–230,302–306,324–336；不可只凭赋值顺序断定回调重提失败。补旧投递不得释放新 Busy。 |
| CJ129 五种生命周期 | 部分 | S:198–205,228–241,394–397 与 Q:205–216 区分终态、通知和两层排空。历史句柄不计入 drained，但存储释放仍与观察句柄绑定。 |
| CJ130 尽早释放工作存储 | 冲突 | S:81–94,228–241、H:31–32：历史 Run 继续保活 Graph、Callable 和 Workspace。登记时 S:329–333 的 vector 移动或扩容发生在锁内；小型内联捕获迁移可执行用户 move 和源对象析构（`include/caors/core/erased_storage.h:93–100,119`、`storage_ops.h:43–47`）。finish 的锁外通知不能证明所有用户析构均在锁外。 |
| CJ131 静态接纳失败原子性 | 部分 | S:352–387 构造、预留、登记、抢 Busy 后才执行，输入 Graph 为 const 引用。T:35,486 检查满和席位扩容失败；一般分配异常与提交后工作项构造的保证见下节。未来 Binding 的移动保证未知。 |
| CJ132 Joined 发布 | 未实现，后期 | G:30–45 的 Context 只有检查取消、fail、Scratch；S:139–162 只有静态后继，缺子图接纳、父返回后发布和 joining。 |
| CJ133 关闭与接纳 | 部分 | S:357–359,375–378,390–393 关闭只拒绝新顶层图；已预留许可可兑现（Q:113–136；T:58–65）。既有 Run 动态接纳子图尚无入口。 |
| CJ134 终态优先级 | 已满足 | S:148–155,218–226,307–314；T:387–424 覆盖在途失败优先于取消。 |
| CJ135 happens-before | 部分 | 静态边和终态观察有 owner mutex 同步（S:148–162,188–196,218–231,302–322）；T:454 验证汇合。父子图两方向未知，等待动态子图实现。 |
| CJ136 保留五类 | 已满足 | G:31,52,59；H:16,35。现有入口可承接扩展。 |
| CJ137 Target 边界 | 已满足 | `src/CMakeLists.txt:88–93,105–108`；适配层包含两个模块，只有组合目标同时依赖二者。 |
| CJ138 Gneiss 门禁 | 外部门禁，未验证 | 实施计划:19–28；路线图:24–26。仓内宿主或安装探针不能替代下游迁移验收。 |
| CJ139 先审计和基线 | 本次完成审计 | 实施计划:32–42，T:25–末尾。可开始 JOB-001；新增场景与 Benchmark 尚未执行。 |
| CJ140 分期独立验收 | 规划，待逐期验收 | 实施计划:17–28；路线图:40–44。此次没有改变全库发布计划。 |

## 耦合、错误边界与改动去向

- **复用。** Builder 的图校验和静态拓扑（S:246–290）、节点认领/传播/失败优先级（S:96–162,218–225）、回调期 Scratch、执行器的单次许可及 Async 观察协议可以分别保留。普通宿主 pump 已证明调用线程可直接执行同一 Callable，无需为每个节点走一次 Executor 投递（S:398–425）。
- **重构。** S:59–90 的 Run 构造读取 owner 的批次配置并同时持有执行许可；S:165–211 的 dispatch 将批次号、许可、deliveries 及执行后重新调度耦合；S:212–241 既决定终态也回收后端资源、通知和注销。JOB-002 可先统一 claim → context/execute → finalize/propagate → terminal 决议，保留锁内状态变更和锁外交付；将自动后端的批次许可留在驱动侧。CJ130 需把长期可观察的终态从可释放的工作区拆开，同时保活旧投递仍访问的最小状态（S:184–195,198–206）。不能在 finish 直接清空 batches 就宣称可回收。
- **异常与未证实路径。** G:48 的函数签名和 `include/caors/core/unique_function.h:128–130` 要求节点 nothrow；`ctx.fail()` 是显式业务失败。S:338–346 的零参数配置在启用异常时抛 invalid_argument，否则 fatal；特征宏见 `include/caors/base/config.h:9–20`。Builder、Run 和回调 vector 的标准分配（S:248–249,262–284,331–333,363–365,379）没有统一 catch，result 并不保证所有 OOM 都变成 job_error。S:367–371 显式保留 OOM/closed，其余预留错误映射 full（含第三方若返回 invalid）。Q:95–107 的 bad_alloc 转译有条件编译。S:182–209 在发布后于 noexcept dispatch 构造擦除工作项；内联取决于布局和可无异常迁移（`erased_storage.h:93–104`），没有跨全部 ABI 的静态断言或故障注入证据。不能笼统承诺此处可恢复失败。Linux CI 的无异常探针见 `.github/workflows/linux.yml:80–86`，不代表完整 Jobs 无异常 OOM 运行验证。
- **新增留给后续。** JOB-003 手动接纳、JOB-004 独占 Inline、JOB-005 定向 pump 及归属错误，再由 JOB-006 验证线性化和存储回收。CJ10 的间接嵌套边界、通用分配错误策略和 CJ130 的捕获析构规则需在改动相应契约前定案。Persistent Driver、Joined、Lane、多域不进入本轮或 JOB-001（实施计划:34–42 及阶段 C–F）。

## JOB-001 测试清单

优先扩充 T，以现有真实的 manual_executor 控制每一次投递；并发用例使用 latch 或 barrier 和有界测试超时。新增测试尚未编写。表中“观察”用于报告当前差异，不能把缺陷写成必须保持的绿色断言。

| 场景 | 已有起点 | JOB-001 的输入、动作与判断 |
|---|---|---|
| 空图和构图错误 | S:246–290,386；T:25 | 空 Builder build 后交给零普通/零续体容量的执行器，断言 submit 成功、ready、succeeded、同步晚通知一次、可重提；close 后拒绝。保持重复边与双节点环的现有错误，分别测试自环 invalid 和空 job_function invalid。 |
| 依赖、失败与独立分支 | T:114,454；S:122–162 | 运行菱形图，其中一路失败，其共用后继只跳过一次；独立链完整执行，计数和终态正确。分别用纯后端 poll 和宿主 pump 穿插；保留跨 worker 普通数据写入后由 join 节点读取的用例。 |
| 取消与失败优先 | T:72,359,387；S:307–315 | 分别在首次认领前、节点已进入、终态后请求；用 latch 固定一个在途节点。断言首次有效、重复无效、取消后未认领节点不执行、在途退出前不 ready；已进入节点调用 fail 时终态 failed。 |
| 同图 Busy、重提及旧投递 | T:52,332；S:182–205,218–241,375–387 | 单节点图用宿主 pump 完成，保留后端未执行的旧工作项。在完成回调内向同一 Scheduler 重提图副本（续体容量充足），保存新句柄；只 poll_n(1) 消费旧项，确认新图未运行、第三次 submit 仍 busy。再运行新项，两代各执行一次。另用两个 Scheduler/独立队列同时提交同一图，释放执行前须恰有一个成功。 |
| 许可不足、关闭与原子接纳 | T:35,486；Q:52–86,89–110 | 两批图留一个可用许可，第二次预留返回 full 或注入扩容 OOM；断言零节点启动、所有先前席位可重新取得、drained、归还席位后同图可重提。用满足 E:88–97 的测试适配器转发真实 executor，卡在预留返回前后关闭 Scheduler，验证 S:377 的复查与全部回收。普通容量满与执行器 closed 分开测。 |
| 关闭、终态与 Drain | T:58–69,155–173；S:198–206,239–241,390–397 | 已接纳后关闭 Scheduler 和 Executor，自动后继仍完成；宿主 pump 先结束图时，保留历史句柄，再消费剩余旧投递，依次观察 ready、Scheduler drained、Executor stopped。持有一个其他生产者的许可，验证后两者可不同步。 |
| Completion、重入及恢复线程 | T:72,314；S:324–337 | 完成前登记两个回调，用同步点让另一线程在完成前后登记，逐个计数恰一次；回调中读 status。对晚登记记录调用线程并检查返回前已调用；对早登记用 latch 固定交付中而 Run 已 ready、Scheduler 尚未 drained。单独验证 await_job 在宿主 Executor 轮询后才恢复，取消等待者不取消图。 |
| Scratch 和嵌套边界 | T:176,426；S:19–26,139–148,294–300,398–400 | 成功/失败/取消与双 worker 复用现有检查，保持借用期内核对齐和对象析构计数。节点内调用 Jobs pump 返回 0，wait/help_until 返回 forbidden；与现有轮询另一后端的 Scratch 用例分别记录，避免用悬空地址解引用作断言。 |
| 公平协助、批次预算、历史存储 | T:281,332；S:59–79,401–425 | 两个独立 Run 以 pump(0/1/2) 检查实际节点数和轮换；长链检查一次 poll 与一次节点推进的区别。用 weak_ptr 观察仅 Graph Callable 持有的探针，丢弃图、保留终态 Run 并排空，记录捕获仍存活；把提前回收留作 CJ130 目标。 |
| 异常与锁外析构的证据边界 | T:486；S:329–333,340–345 | 分开记录 Executor 资源注入与标准分配失败的覆盖面。用小型、可无异常移动、带析构观测的回调检查登记期间的迁移；验证重入应使用外部同步和独立进程超时。不要让自锁挂死整个套件，也不把终止进程当成可恢复 OOM。 |

## 可执行命令和验证范围

在仓库根目录运行。Windows 使用独立输出目录、VS 2022 generator 及已预填的依赖缓存；普通 PowerShell 可运行。首次联网配置可去掉离线选项。

```powershell
cmake --preset windows-vs2022-debug -B build/job-000-vs -DCAORS_DEPENDENCY_OFFLINE=ON
cmake --build build/job-000-vs --config Debug --parallel 4 --target caors_jobs_scheduler_test caors_execution_manual_executor_test caors_execution_thread_pool_test caors_execution_serial_executor_test caors_async_runtime_test
ctest --test-dir build/job-000-vs -C Debug --output-on-failure --no-tests=error --timeout 120 -R '^caors[.](jobs[.]scheduler|execution[.](manual_executor|thread_pool|serial_executor)|async[.]runtime)$'
```

Linux 原生与单线程 Web 的复验入口如下；Web 命令在已激活仓库 CI 所用 emsdk 且有 Node 的 shell 中单独执行。Node 协议目标包含 Jobs 用例。浏览器与安装迁移另见 `.github/workflows/emscripten.yml:75–98`，TSan 原生目标和正则见 `.github/workflows/linux-stress.yml:88–99`。

```sh
cmake --preset linux-clang-debug
cmake --build --preset linux-clang-debug --target caors_jobs_scheduler_test caors_async_runtime_test
ctest --preset linux-clang-debug --output-on-failure --no-tests=error --timeout 120 -R '^caors[.](jobs[.]scheduler|async[.]runtime)$'
```

```sh
emcmake cmake --preset emscripten-static-release -G Ninja
cmake --build --preset emscripten-static-release --target caors_web_protocol_test
ctest --preset emscripten-static-release --output-on-failure --no-tests=error --timeout 90 -R '^caors[.]web[.]protocol$'
```

**验收边界。** 本报告只审计现行入口。JOB-001 先补充上述用例并记录可复现的现状；JOB-002 及以后才改变运行机制。Linux、Web、sanitizer、无异常运行及 Benchmark 本轮均未执行，v0.10.0 的[历史发布验收](2026-12-08-v0-10-0-acceptance.md)单独保留。

### 本轮实测与失败复现

2026-12-09，Windows x64、Visual Studio 2022、MSVC 19.41.34123、Debug，针对源码快照 `1ad210c4`。上面的 Windows 配置和五个目标的构建退出码均为 0。CTest 两次均为 **4/5**，复跑退出码 8。Jobs Scheduler、Manual Executor、Serial Executor、Async Runtime 通过；Thread Pool 失败。此结果针对现有用例，未实施 JOB-001 的增量测试。

```powershell
$dir = (Resolve-Path build/job-000-vs).Path
$env:Path = (Join-Path $dir 'src/Debug') + ';' + $env:Path
& "$dir/tests/Debug/caors_execution_thread_pool_test.exe" '[pool.allocation]' --rng-seed 1131610602
$LASTEXITCODE
```

该过滤器独立运行返回 **3**；同 seed 运行完整线程池可执行文件也返回 3。单独运行 `[p05]` 通过（163 个断言）；仅用于定位的排除过滤器 `~[pool.allocation]` 通过（7 个用例，366 个断言）。单独用 CTest 重新运行完整 Thread Pool 返回 8。故障用例在 `tests/execution/thread_pool/thread_pool_test.cpp:199–215`，按分配序号注入 bad_alloc，然后检查构造抛出与 bytes_in_use 清零；注入点见 `tests/failing_resource.h:20–30`。详细日志最后打印了若干次第 213–214 行断言通过，随后进程退出，没有给出下一次失败的调用栈。**具体分配序号、退出来源及是否依赖 MSVC Debug STL 尚未确认。** JOB-001 应在同一 Debug 配置抓取首次未处理异常或终止栈，并区分线程池构造、队列初始化与测试夹具；Jobs 图提交的许可扩容用例 T:486 是另一条路径。

后续排查定位了第六次分配的终止栈，修复和复验结果见 [JOB-001 前置验收](2026-12-09-jobs-baseline-preflight.md)。
