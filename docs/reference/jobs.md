<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Jobs 静态任务图

Jobs 运行同步、无异常的 CPU 工作。宿主可以提供 Execution 执行器自动推进，也可以直接在调用线程按节点预算推进。需要等待外部 I/O 的代码使用 [Async](tasks.md)。图拥有节点的可调用对象，调用方负责保活其中借用的数据。

## 创建与提交

v0.10.0 使用者可按[升级指南](../guides/upgrade-v0-11.md)选择线程池、逐帧推进或同步执行，并核对运行库部署。

包含 `caors/jobs/scheduler.h`。用 `job_graph_builder::add` 登记接受 `job_context&` 的 `noexcept` 函数，取回当前构建器内的节点编号。`precede(a,b)` 表示 a 完成后 b 才能执行，非法编号、自环与重复边在登记时报告。`std::move(builder).build()` 检查环并生成可复用的图。`scheduler.submit(graph)` 返回独立的 `job_run`，一个图的所有副本共享同一次运行限制。再次提交正在运行的图返回 `busy`。空图直接成功。

调度器为每次执行维护依赖计数和就绪队列。前驱写入的结果对后继可见。自动调度按拓扑层将节点分批，每批预留一个执行器续体席位。同层批大小取每轮节点预算和按并发轮数均分层宽的较小值。长链每层只有一个节点，所需预留数等于链长。一个执行轮次可用剩余预算直接运行新就绪的后继。固定席位用尽时返回 `job_error::full`，续体扩容分配失败时返回 `job_error::out_of_memory`。两种情况下均归还已取得的许可，整张图可以重试。

启用 C++ 异常时，`submit` 准备 Run 工作区或扩展活动列表的标准分配失败会传播 `std::bad_alloc`。此时没有节点开始，已预留的席位随本次接纳回收，可以重试。执行器报告的续体扩容失败仍通过返回值中的 `job_error::out_of_memory` 处理。

## 驱动与关闭

- 需要在当前调用中完成一张图时，调用 `caors::jobs::execute_inline(graph)`。它只在调用线程执行这张图，返回值中的 `job_status::failed` 表示节点报告了失败。图已被占用时返回 `job_error::busy`，在作业内调用返回 `job_error::forbidden`。Web 上也可以使用，调用会持续到整张图执行完毕。
- `scheduler(target, batch_size, max_pumps)` 借用目标执行器，每个图同时最多安排 `max_pumps` 个自动执行轮次，每轮最多执行 `batch_size` 个节点。单个节点不可抢占。
- 游戏主循环可以持有 `caors::jobs::scheduler jobs{caors::jobs::manual_drive};`。提交非空图后，每帧调用一次 `jobs.pump(4)`，在调用线程上最多执行四个就绪节点，返回实际执行数。手动模式无需 Executor 和续体席位。原生线程只调用 `wait()` 时，需要另有线程负责推进。
- `pump(n)` 让调用线程跨活动图轮换，最多运行 n 个就绪节点。原生外部线程可调用 `run.wait()` 纯等待，或调用 `scheduler.help_until(run)` 协助执行。作业内拒绝嵌套驱动或阻塞等待。单线程 Web 由宿主按帧预算轮询手动执行器或协助运行节点，`wait/help_until` 返回 `forbidden`。
- 要把本帧预算留给某次运行，可调用 `jobs.pump(run, 4)`。本次调用只执行该 Run 中至多四个就绪节点，返回实际执行数。返回零可能表示节点仍在其他线程执行，可用 `run.ready()` 判断是否完成。单个节点会运行到返回，预算只限制节点数。自动模式下，执行器仍可独立推进。无效或属于其他调度器的句柄返回 `invalid`，作业内对本调度器的嵌套调用返回 `forbidden`。
- 节点调用 `ctx.fail()` 标记自身失败。调度器跳过直接或间接依赖它的节点，包括同时依赖成功与失败前驱的汇合节点。独立分支继续运行，全部收尾后图报告 `job_status::failed`。
- `run.request_cancel()` 作用于整张图。尚未开始的节点都跳过，在途节点可用 `ctx.stop_requested()` 检查取消并自行收尾。自己的 `ctx.fail()` 也使本节点的查询返回真。已有节点报告失败时，最终状态为 `failed`；其余被取消的图报告 `cancelled`。已产生的副作用由业务管理。
- `run.on_complete(...)` 的回调在锁外执行一次，已完成时在登记线程立即调用。观察到终态后可以重提同一张图。历史 `job_run` 可继续查询状态；调度器在终态发布后于锁外释放本次执行的图引用和工作区。宿主保留的 `job_graph` 副本继续拥有图及其捕获。
- `scheduler.close()` 关闭新接纳。继续驱动到 `scheduler.drained()`，等候终态前已登记的完成通知和此前排队的自动执行轮次收尾，然后销毁调度器和执行器。

## 节点临时内存

同步节点可以通过 `ctx.scratch_resource()` 取得当前线程的 PMR。例如在回调内用 `std::pmr::vector<int> candidates{&ctx.scratch_resource()}` 保存候选索引。回调退出时先析构局部容器，再由调度器回滚节点的分配。嵌套轮询的内层节点有自己的回滚位置，宿主协助执行时也遵循同一规则。

借用仅在本节点的执行线程及回调期间有效。要交给后继、完成回调或其他线程的结果，应写入调用方持有的存储。原位构造的对象须由节点在返回前析构。需要处理内存不足的 `noexcept` 节点可用 `memory::try_allocate_block` 从该资源申请存储，失败时调用 `ctx.fail()` 并返回。[裸存储接口](memory.md#memory_block)

作业专用 Arena 在节点第一次请求时接入，已申请的块留给同一线程后续节点复用，线程退出时归还。宿主自己的 `memory::thread_scratch()` 可独立使用。

## 并行算法与协程

`caors/jobs/parallel.h` 提供 `parallel_for`、`parallel_for_each` 和 `parallel_reduce`，均返回图执行句柄，grain 必须大于零。归约先按连续固定分块求局部结果，再按块编号从小到大与初值合并。输入区间、输出引用及借用对象须活到 run 终态，归约输出在末节点写入。相同输入和 grain 的合并次序固定。

安装包可通过 `find_package(caors CONFIG REQUIRED COMPONENTS jobs)` 请求作业调度，链接 `caors::jobs`。协程等待作业时，请求 `async_jobs` 并链接 `caors::async_jobs`。包含 `caors/integration/await_job.h`，在协程中用 `co_await caors::integration::await_job(run)` 取得图的终态。取消观察者会撤回本次等待。需要停止 CPU 工作时显式调用 `run.request_cancel()`；运行时登记的外部生产者保留到图的实际完成回调。
