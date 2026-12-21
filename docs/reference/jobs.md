<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Jobs 作业图

Jobs 运行同步、无异常的 CPU 工作。宿主可以提供 Execution 执行器自动推进，也可以直接在调用线程按节点预算推进。需要等待外部 I/O 的代码使用 [Async](tasks.md)。图拥有节点的可调用对象，调用方负责保活其中借用的数据。

## 创建与提交

包含 `caors/jobs/scheduler.h`。用 `job_graph_builder::add` 登记接受 `job_context&` 的 `noexcept` 函数，取回当前构建器内的节点编号。`precede(a,b)` 表示 a 完成后 b 才能执行，非法编号、自环与重复边在登记时报告。`std::move(builder).build()` 检查环并生成可复用的图。`scheduler.submit(graph)` 返回独立的 `job_run`，一个图的所有副本共享同一次运行限制。再次提交正在运行的图返回 `busy`。空图直接成功。

调度器为每次执行维护依赖计数和就绪队列。前驱写入的结果对后继可见。自动调度按拓扑层将节点分批，每批预留一个执行器续体席位。同层批大小取每轮节点预算和按并发轮数均分层宽的较小值。长链每层只有一个节点，所需预留数等于链长。一个执行轮次可用剩余预算直接运行新就绪的后继。固定席位用尽时返回 `job_error::full`，续体扩容分配失败时返回 `job_error::out_of_memory`。两种情况下均归还已取得的许可，整张图可以重试。

启用 C++ 异常时，`submit` 准备 Run 工作区或扩展活动列表的标准分配失败会传播 `std::bad_alloc`。此时没有节点开始，已预留的席位随本次接纳回收，可以重试。执行器报告的续体扩容失败仍通过返回值中的 `job_error::out_of_memory` 处理。

## 驱动与关闭

- 需要在当前调用中完成一张图时，调用 `caors::jobs::execute_inline(graph)`。它只在调用线程执行这张图，返回值中的 `job_status::failed` 表示节点报告了失败。图已被占用时返回 `job_error::busy`，在作业内调用返回 `job_error::forbidden`。Web 上也可以使用，调用会持续到整张图执行完毕。
- `scheduler(target, batch_size, max_pumps)` 借用目标执行器，每个图同时最多安排 `max_pumps` 个自动执行轮次，每轮最多执行 `batch_size` 个节点。单个节点不可抢占。
- 游戏主循环可以持有 `caors::jobs::scheduler jobs{caors::jobs::manual_drive};`。提交非空图后，每帧调用一次 `jobs.pump(4)`，在调用线程上最多执行四个就绪节点，返回实际执行数。手动模式无需 Executor 和续体席位。若只用 `run.wait()` 等待，须由其他线程推进未完成的图。
- `pump(n)` 让调用线程跨活动图轮换，最多运行 n 个就绪节点。作业内嵌套调用该重载返回零。
- 对未声明显式执行域的图，支持后台线程的平台可在作业和执行器回调之外调用 `run.wait()` 纯等待，或调用 `scheduler.help_until(run)` 协助执行各图直到指定图结束。单线程平台、作业内、执行器回调内或图中声明了至少一个显式执行域时，均拒绝这两种阻塞操作，返回 `job_error::forbidden`。可改用完成回调或 Async 等待，并继续驱动相关执行域。
- 要把本帧预算留给某次运行，可调用 `jobs.pump(run, 4)`。本次调用只执行该 Run 中至多四个就绪节点，返回实际执行数。返回零可能表示节点仍在其他线程执行，可用 `run.ready()` 判断是否完成。单个节点会运行到返回，预算只限制节点数。自动模式下，执行器仍可独立推进。无效或属于其他调度器的句柄返回 `invalid`，作业内对本调度器的嵌套调用返回 `forbidden`。
- 节点调用 `ctx.fail()` 标记自身失败。调度器跳过直接或间接依赖它的节点，包括同时依赖成功与失败前驱的汇合节点。默认策略 `job_failure_policy::continue_independent` 允许独立分支继续运行，全部收尾后图报告 `job_status::failed`。
- 将 `job_run_options::failure_policy` 设为 `job_failure_policy::cancel_remaining` 后，调度器在节点退出、持锁观察失败时停止领取该运行树的剩余节点，向在途节点请求取消。子图失败同样作用于根图，其他运行不受影响。调用 `ctx.fail()` 到节点返回之间，其他线程仍可领取节点。失败不会回滚已发生的写入。
- `run.request_cancel()` 作用于整张图。首次发出取消请求返回 `true`，已请求取消或已达终态返回 `false`。判断在途节点是否全部退出并进入终态用 `run.ready()`。取消后尚未开始的节点都跳过，在途节点可用 `ctx.stop_requested()` 检查取消并自行收尾。自己的 `ctx.fail()` 也使本节点的查询返回真。已有节点报告失败时，最终状态为 `failed`；其余被取消的图报告 `cancelled`。已产生的副作用由业务管理。
- `run.on_complete(...)` 的回调在锁外执行一次，已完成时在登记线程立即调用。观察到终态后可以重提同一张图。历史 `job_run` 可继续查询状态；调度器在终态发布后于锁外释放本次执行的图引用和工作区。宿主保留的 `job_graph` 副本继续拥有图及其捕获。
- `scheduler.close()` 关闭新接纳。继续驱动到 `scheduler.drained()`，等候终态前已登记的完成通知和此前排队的自动执行轮次收尾，然后销毁调度器和执行器。

## 节点临时内存

同步节点可以通过 `ctx.scratch_resource()` 取得当前线程的 PMR。例如在回调内用 `std::pmr::vector<int> candidates{&ctx.scratch_resource()}` 保存候选索引。回调退出时先析构局部容器，再由调度器回滚节点的分配。嵌套轮询的内层节点有自己的回滚位置，宿主协助执行时也遵循同一规则。

借用仅在本节点的执行线程及回调期间有效。要交给后继、完成回调或其他线程的结果，应写入调用方持有的存储。原位构造的对象须由节点在返回前析构。需要处理内存不足的 `noexcept` 节点可用 `caors::try_allocate_block` 从该资源申请存储，失败时调用 `ctx.fail()` 并返回。[裸存储接口](memory.md#memory_block)

作业专用 Arena 在节点第一次请求时接入，已申请的块留给同一线程后续节点复用，线程退出时归还。宿主自己的 `caors::thread_scratch()` 可独立使用。

## 并行算法与协程

`caors/jobs/parallel.h` 提供 `parallel_for`、`parallel_for_each` 和 `parallel_reduce`，均返回图执行句柄，grain 必须大于零。归约先按连续固定分块求局部结果，再按块编号从小到大与初值合并。输入区间、输出引用及借用对象须活到 run 终态，归约输出在末节点写入。相同输入和 grain 的合并次序固定。

安装包可通过 `find_package(caors CONFIG REQUIRED COMPONENTS jobs)` 请求作业调度，链接 `caors::jobs`。协程等待作业时，请求 `async_jobs` 并链接 `caors::async_jobs`。包含 `caors/integration/await_job.h`，在协程中用 `co_await caors::integration::await_job(run)` 取得图的终态。取消观察者会撤回本次等待。需要停止 CPU 工作时显式调用 `run.request_cancel()`；运行时登记的外部生产者保留到图的实际完成回调。

需要直接检查观察失败时使用 `co_await caors::integration::try_await_job(run)`。
根作用域拒绝完成通知时，返回 `admission_rejected` 及 `submission` 中的接纳错误。
等待撤回返回 `cancelled`，图本身失败或取消则由成功观察到的 `job_status` 表达。
观察失败不停止调用方已经提交的图。

## 作用域持有的作业

使用同一个 `async_jobs` 组件。调用 `caors::integration::submit_job(owner, scheduler, graph, options)`
可以让 `scope` 跟踪整次执行。带参数的图在 `graph` 后传入 `std::move(binding)`。
先登记作用域，再提交图。失败返回的 `scoped_job_error` 用 `std::variant` 区分
`submit_error`（活动接纳或准备时内存不足）与 `jobs::job_error`（调度器拒绝）。
启用异常时，准备阶段的 `std::bad_alloc` 转成 `submit_error::out_of_memory`。
失败会归还预留的活动，参数仍由调用方持有。

成功时的 `scoped_job` 提供两种观察方式。

- `run` 提供图终态、协作取消和完成通知。图可能在提交返回前完成。
- `retired` 是共享操作，调度器释放执行工作区、交付并销毁终态前已登记的回调后，发布同一个
  `job_status`，随后归还作用域活动。丢弃句柄或撤回等待不会解除跟踪。

`owner.close()` 关闭新接纳，`owner.request_cancel()` 向已登记的运行树传播取消。
作用域已请求取消但仍开放时，可以接纳并直接返回已取消的运行。
等待 `owner.join()` 时仍须推进所需执行域。作用域不跟踪终态之后另行登记的同步回调、
其他持有者保留的图捕获，或回调自行启动的外部设备工作。销毁执行器之前仍须检查
`scheduler.drained()`，因为此前排队的轮次可能还没有返回。

## 运行参数和算法组合

用 `job_graph_builder_for<T>` 登记接收 `(job_context&, const T&)` 的节点。先用 `run_binding<T>::own(...)` 构造一次提交的参数，或用 `borrow(std::cref(value))` 借用参数，再调用 `submit(graph, std::move(binding))` 或同形式的 `execute_inline`。成功才转移句柄，拒绝接纳或分配异常时可重试。借用的数据须活到终态。对参数中指针、引用和 `reference_wrapper` 指向的可变数据，由宿主同步访问。

`parallel_for_blocks` 将节点上下文与半开区间传给回调。宿主可使用 `partition_grain` 按并发度提示计算粒度，块内用 `stop_requested()` 协作取消。`add_parallel_for_blocks` 返回可连接到前驱与后继的两个端点。`parallel_transform` 和 `parallel_scan` 允许等长、互不重叠的区间以及同类型的原位输出。取消时输出可能已经部分修改。`parallel_transform_reduce` 按块编号合并，前缀扫描支持 inclusive 与 exclusive，两者均采用调用方给定的初值。宿主在需要事务性更新时使用独立输出缓冲区。

## 结构化子图的预算

```cpp
caors::jobs::job_run_options options{
    .subgraphs = {.max_live_nodes = 128, .max_total_nodes = 512, .max_depth = 2}};
auto frame = scheduler.submit(graph, options);
```

三个额度只用于本次 Run，所有后代共享。每个被接纳的子图按节点数计入活跃和累计额度，空子图占一份。子图终态归还活跃额度，累计额度保留至本次运行结束。直接子图的深度为一。普通 `submit(graph)` 的额度均为零；静态图照常执行，节点尝试 `ctx.spawn_joined(child)` 返回 `job_error::full`。父节点决定是否调用 `ctx.fail()`。同步执行和带绑定的提交同样接受 `job_run_options`。

子图在父回调返回且 Scratch 回收后才能开始，父后继等待已接纳子图的终态。父回调失败会撤回尚未发布的子图。顶层取消覆盖整棵运行树，调度器关闭后，已有 Run 仍可在剩余预算内接纳子图，目标执行器关闭时新申请的一次性许可可能遭拒。`parallel_for_joined` 复用相同的接纳规则。

## 持续驱动、Lane 与执行域

`scheduler::with_drivers(driver_executor_ref{executor}, options)` 在创建时预留整个调度器共享的持续席位，选项分别控制每轮节点数、全局席位数及单 Run 自动并发度。使用后先关闭调度器并推进至排空，再释放执行器。手动执行器和线程池可以创建稳定的 `executor_lane`；普通容量、续体容量、并发上限和轮转权重各自配置。权重决定调度机会，任务开始后自行运行到返回。宿主主动 pump 的节点由宿主管理并发。

使用 `builder.add_domain(job_affinity::required)` 或 `preferred` 取得局部编号，登记节点时传入该编号。在 `job_run_options::domains` 中为每个显式域提供一个宿主执行入口；绑定表仅在提交期间借用，执行器本身须活到投递排空。Required 节点只经绑定入口执行。Preferred 允许宿主协助。同步执行可运行全 Preferred 图，遇到 Required 域返回 forbidden。多域运行的等待限制见[驱动与关闭](#驱动与关闭)。子图默认域继承父节点的执行域，子图的显式域要映射到父图已绑定的域。

## 节点观测

`job_run_options::observer` 接受共享持有的 job_observer，子图继承，工作区退役时释放。
未设置时不额外读钟或预留时间数组。默认只记录节点回调的开始和返回。
`measure_waits` 另在接纳时为每个节点预留一个时间点。工作区开放至依赖满足为依赖等待，
依赖满足至实际开始为排队。根节点在开放时就绪，子图开放前的父回调时间不计入子图等待。

回调在调度锁外同步执行，可并发，不能等待本图或抛出。未开始的节点无样本。
节点号只在对应图中有意义，depth 标示子图层次。时间包括用户回调中的等待，
不等同于 CPU 用时。观测开销可能推迟后继就绪，跨节点相加会重复计算重叠时间。
宿主负责在模块卸载前释放观察器及外部副本。

链接 `caors::jobs_diagnostics`，使用 `caors/integration/jobs_diagnostics.h` 中的
`integration::job_trace` 可分别累计执行次数、失败次数和三个阶段的纳秒数。
可选 Trace Sink 只记录实际执行切片，执行器工作项可能一次驱动多个节点。
见[独立消费者](../../tests/installed_package/components/jobs_diagnostics.cpp)。
