---
document_id: caors.greenfield.execution-async-jobs-design
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Execution / Async / Jobs 详细设计

## Execution

依赖 Base、Platform、Memory、Containers、Core。executor_ref 为非拥有协议，必须活过投递与工作完成；工作为 move-only callable。submit 采用显式结果：接受后 executor 拥有工作，拒绝返回未消费工作；不得以 bool 隐藏所有权。执行器对已接纳的工作负责，宿主持续驱动直至排空。工作项为 `unique_function<void() noexcept>`，提交者负责在回调内处理可能抛出的异常。需要向等待方交付异常的任务可使用 Async。队列满拒绝，不隐式阻塞。提交与关闭共享线性化状态 open→closing→closed；关闭后拒绝新工作，Drain 继续执行已接纳工作并兑现已有预约。回调不持锁，worker 禁止 join 自身。

manual_executor 由宿主 pump，固定批次；serial_executor 保证不并发执行，不承诺固定线程；thread_pool 固定 worker，初版共享队列，work stealing 需实测。timer_service 使用 steady_clock，定时到期仅代表可投递，取消与到期竞争只交付一次；定时目标关闭必须有失败通道。Web 单线程使用 manual_executor，不提供阻塞等待。队列若实现 SPSC/MPSC，明确生产者/消费者数量、内存序与回收；不默认无锁。

## Async

依赖 Base、Memory、Core、Execution。task<T> 冷启动、move-only、单消费者；启动前析构销毁帧，启动后由 scope/完成状态持有，不允许直接销毁运行中帧。需要动态分配的协程帧默认使用 CAORS 固定默认资源。协程可用一个按值传递的 `frame_resource` 形参选择专用资源，选择仅作用于本次调用。帧在创建任务时分配，启用异常时分配失败在调用点报告 `std::bad_alloc`。资源须活过帧并支持其分配与释放所在线程。完成状态 pending→success/error/cancelled，CAS 或锁保护唯一终态；先发布结果再通知续体，回调不持锁。取消 token 为协作信号，取消请求不等于终态；注销等待或静止期规则明确。外部 completion_source 持有共享状态，最后 producer 消失而未完成则发布 broken completion 错误。

续体绑定 executor；不得假设提交必成功。采用已核对的 [v0.9.0 续体预约基线](../../records/2026-12-06-greenfield-p05.md)，由 CAORS 接纳并承诺投递回调的操作，在启动前取得预约。独立外部生产者可先启动，各等待者仅在需要挂起时向自己的执行器预约。普通队列容量固定，续体席位默认按需增长，也允许预热或显式固定容量。兑现已有预约无需再分配队列节点。Drain 必须兑现已接受预约并在约定执行环境恢复一次。预约失败时，尚未接纳的操作返回错误，等待独立生产者的协程在等待点收到失败，其他已登记的等待者继续有效。预约成本与两种替代方案已完成[同机对照](../../../benchmarks/results/2026-12-06-greenfield-p05-continuations.md)。when_all 等待全部收口，when_any 返回首个终态但其余任务仍归 scope 管理；timeout 请求取消，不提前销毁任务。异常以 exception_ptr 或专业错误传递。

### 场景卸载

场景脚本由场景作用域持有，跨场景的资源加载由资源管理器的作用域持有。卸载时，宿主调用 `scene.close()` 关闭接纳，再用 `scene.request_cancel()` 请求协作取消。场景外的管理任务等待 `scene.join()`，宿主继续驱动相关执行器，汇合后才能销毁脚本借用的场景对象。

已经挂起的脚本在原执行器收尾。撤回共享等待先成功时，该等待报告 `operation_cancelled`。资源先发布结果时，脚本可取得结果。其他场景的等待和生产者各自继续。运行中的脚本在主动检查令牌或自然返回时收尾，因此场景卸载可能跨帧。只有出现带明确回收时限、协作取消无法满足的游戏需求时，才重新评估强制 Abort。本版按协作取消与排空验收。

## Jobs

依赖 Base、Memory、Containers、Core、Execution。graph_builder 构建不可变 DAG，freeze 检查节点/边、重复边、环与容量；提交实例持有 graph 与独立计数状态，handle 包含调度域与代数。节点状态 pending→ready→running→terminal；每条边仅消费一次，前驱完成的 release/acquire 或等价同步建立可见性。失败/取消默认跳过依赖后继，独立分支可继续，最终汇总失败；提交拒绝不得留下悬空计数。调度器关闭停止接纳并收口所有图；不能在受限 worker 内阻塞等待同池任务。并行 for 分块，空区间成功；reduce 明确分块合并顺序，浮点不保证跨平台确定性。worker scratch arena 由宿主/调度器管理，任务结束先析构对象再 reset，不允许结果借用 scratch。初版不依赖 Async，await_job 由 Integration。

验收 V-X01 submit/close 竞争、满载、拒绝归还、worker 自等待；V-X02 timer 取消与关闭、Web pump；V-A01 完成/取消/续体预约竞争、帧分配失败、scope 关闭；V-J01 DAG 环、失败传播、计数与可见性、拒绝收口；V-J02 scratch 寿命、parallel reduce、吞吐与尾延迟。续体预约与 Drain 的专项证据见 [P05-A 记录](../../records/2026-12-06-greenfield-p05.md)，上述各项的整体验收仍待执行。


### ADR-003
满队列→Closing/Drain→已接纳操作完成→预约兑现→续体恰好恢复一次→排空→Closed。固定线程执行器验证线程亲和，线程池验证执行环境而非同一 worker。独立完成通道仅作对照，不预设替换。
