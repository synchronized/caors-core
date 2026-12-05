---
version: "0.12"
design_status: accepted_direction
implementation_status: repository_verified
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->


# Execution / Async / Jobs

> 文档职责：附件 v0.12 的目标契约。当前行为见 [Execution 与 Async](../../reference/tasks.md) 和 [Jobs](../../reference/jobs.md)，本机覆盖见 [M07 验收](../../records/2026-12-05-async-jobs.md)。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


R08–R10 目标契约；API 为候选，未编译。D01=B、D02–05=A 为最终决策，覆盖早期候选。三个逻辑模块共享 Core/Base，Async 与 Jobs 仅依赖 Execution，不互相依赖；单物理 caors::caors。Gneiss 拥有执行资源与领域调度。

## R08 Execution

EX01–07：非拥有 executor_ref（object + ops），宿主保活。work_item = unique_function<void() noexcept>；try_post(work_item&&) -> result<void,submit_error>，失败不消费，成功接管；不在提交调用栈内执行，但其他线程可立即开始。不提供隐式 dispatch/inline/default executor。manual_executor 提供 poll/poll_n/poll_for，快照批次，新工作下一轮，预算软限制；thread_pool 提供 worker_count、queue_capacity、thread_name、resource，首版 mutex/CV 有界队列；serial_executor 借用底层 executor，串行但不保证固定线程。

EX08–10、EX15：Admission 与 Continuation 分离，后者依赖预留许可/节点，不能无限增长或因普通队列满丢失；在启动/挂起前获得必要资源。accepting → draining → stopped；close 停止新工作，已接受操作保留恢复能力。drained 包括队列、执行中工作及外部恢复许可。禁止强杀线程、销毁运行中 frame、worker 自 join。跨 executor 的许可与关闭竞争是 P0 原型，不宣称已解决。

EX11–14：current_executor/current_worker TLS 由单 CAORS runtime 实现，嵌套 RAII 恢复，不作默认调度。timer_service 使用 steady_clock、最小堆、schedule_at(deadline,executor,work)、cancel(handle)，到期与取消唯一结果，锁外投递；native timer thread，Web poll/平台定时器。Web 单线程不静默模拟 thread_pool，不阻塞主线程。游戏时间/帧属于 Gneiss。

## R09 Async

AS01–09：task<T> lazy、move-only、single-consumer，operator co_await() && 消费；未启动 frame 可销毁，已启动由 operation state 管理；支持 void，首版不支持 T& 或要求 immovable T。无公开 resume/destroy/裸 handle，无无主 detach；scope.spawn(task&&,executor_ref) -> result<join_handle<T>,spawn_error>。子 task 继承环境；schedule_on 显式切换，yield 重排队；父 continuation 回到挂起时 executor；同域允许 symmetric transfer，跨域可靠投递，外部回调线程不直接恢复。

AS10–17：协作取消，source/token/registration，可封装 std::stop_token；父 scope 向子传播，取消不等于结束。scope.close/request_cancel/join/empty；join_handle 析构不取消，scope 未清空析构诊断终止，不隐式阻塞。completion_source 与等待端由 make_completion<T>(runtime) 创建；try_set_value/exception/cancelled 唯一终态，处理提前完成、挂起竞争、重复完成、producer 放弃、取消与 buffer 保活。shared_operation 可复制、一次执行、多消费者，独立 continuation，结果不可变，shared_result<T> 拥有只读结果；单个或最后等待者取消不自动取消 producer。无 IO/Asset/World 依赖，无 scratch 跨挂起。

AS18-R、AS21–31（D01=B）：所有已启动操作必须绑定显式 async_runtime，非全局单例、非复制/移动、允许多实例；不拥有 executor/timer。runtime_options: resource、timers、max_active_operations、on_unhandled_error。runtime.root_scope/close/request_cancel/drained/active_operations；scope 属于 runtime 或父 scope。lazy task 创建时未绑定，启动时绑定，子 task 继承，不可迁移 runtime；可切换 executor。关闭拒绝独立新操作，保留已接受操作必要子调用和清理。runtime 管理外部 producer 直至真实完成/确认取消；首版拒绝跨 runtime 直接等待，显式 bridge 可用。this_coro::runtime/executor/cancellation_token 从 promise 环境读取，不通过默认 TLS 查找。未启动 frame 使用固定长期 heap；operation/scope/shared state 使用 runtime resource；业务数据显式分配。runtime 析构不阻塞，未 drain 为契约违反，不允许活动操作等待自身 runtime drain。

AS19-R（D02=A）：普通 await 返回 T，业务 result<T,E> 保持独立，取消抛 operation_cancelled，未捕获异常通过 exception_ptr 重抛；as_result 显式转换异步错误，不保证整个表达式 noexcept。runtime 提供未观察异常处理。AS20：frame 的分配释放匹配，跨 DLL resume/destroy 代码保活；禁止普通锁跨 await、栈借用逃逸、悬空 coroutine lambda capture。when_all/when_any/sleep_for/sleep_until/schedule_on/yield/with_timeout；when_any 不销毁其余运行操作，timeout 请求取消并等待清理，非可取消 IO 可能延迟返回。首版不实现通用 stream/sender-receiver/frame pool。

## R10 Jobs

JB01–05：同步 CPU job_function = unique_function<void(job_context&) noexcept>；禁止挂起、阻塞 IO、worker 等待同 scheduler job。job_graph_builder.add/precede/build，检查 ID、重复边、自环、DAG；graph 拥有 callable 和拓扑，run 独立依赖计数/完成状态；首版同 graph 不允许并发 run（callable 捕获可变）。

JB06–10：scheduler 借用 executor，submit(graph_ref) -> result<job_run,job_error>；close/drained。入度零 ready，完成减少后继计数，零时发布；依赖边保证内存可见性。内部 ready queue + 有限 worker pump，避免每 job 通用投递；已接受 graph 后继不得因 admission 满丢失，pump 有预算及公平性。首版不实现 work stealing。

JB11–20：run.ready/status/request_cancel/wait，pending/running/succeeded/cancelled/failed；wait 仅可阻塞外部线程。取消协作，运行中结束或主动检查，未开始节点跳过，所有节点最终终态；ctx.fail 显式业务失败，停止相关 run 后续，不回滚外部修改。parallel_for/for_each/reduce 返回 run，显式 grain，固定分块及合并顺序用于确定性归约。Jobs 不依赖 Async，通过 completion callback + completion_source 的组合层 await_job 适配。ECS 依赖推导属 Gneiss。Web manual executor 分批 pump，单 job 不可抢占。静态 DAG，无动态拓扑。

JB21–25（D03–05=A）：宿主可选择共享或独立 Execution thread_pool 实例；静态 DAG，动态 subflow 延后；wait 纯阻塞，不隐式帮助执行；scheduler.pump(max_jobs) / help_until(run) 显式协助，可能执行其他 run，需考虑重入；Web 禁止阻塞 wait/help_until，只有限 pump。

## 关闭协议

停止领域 admission → close runtime/scheduler → 请求取消 → 交错驱动 manual executor、timer、jobs、外部 IO、continuation → 确认 producer 不再访问且 runtime/jobs drain → 释放领域对象及 scope/runtime/scheduler → close/drain executor/timer、join → 按依赖释放资源、registry、DLL。不能先停 executor 再等 scope；不保证不合作的外部操作有有限关闭时间。单 CAORS 物理 runtime 与多个 async_runtime 实例不同。

## 设计验收项目

| ID | 验收目标 | 优先级 |
|---|---|---|
| EV01 | 许可/队列满/关闭竞争 | P0 |
| EV02 | drain 与 producer | P0 |
| EV03 | 跨 DLL frame | P0 |
| EV04 | 跨 DLL TLS | P0 |
| EV05 | 多 runtime 共享 executor 隔离 | P0 |
| AV01 | 提前完成与挂起竞争 | P0 |
| AV02 | 取消与唯一终态 | P0 |
| AV03 | scope close/join/异常 | P0 |
| AV04 | 深层 symmetric transfer | P0 |
| AV05 | shared waiter 注销与结果寿命 | P0 |
| AV06 | Web 恢复 | P0 |
| AV07 | runtime close/start 竞争 | P0 |
| AV08 | 子 task 继承与切换 | P0 |
| AV09 | runtime drain/producer | P0 |
| AV10 | frame/state 分配匹配 | P0 |
| AV11 | 跨 runtime 拒绝 | P0 |
| AV12 | 自等待检测 | P0 |
| JV01 | 依赖 memory order | P0 |
| JV02 | 取消后继终态 | P0 |
| JV03 | pump 公平性 | P1 |
| JV04 | 归约确定性 | P1 |
| JV05 | work stealing 收益 | P2 |
| JV06 | help_until 重入 | P0 |
| JV07 | manual/pump 公平性 | P1 |

原设计的原型范围包括许可跨域获取及释放、timer cancel 同步、队列容量、frame/state 布局、错误处理器、线程封装、callback 注册/注销协议、关闭时清理预算。后续 ABI 与发布矩阵按 M08 验收。
