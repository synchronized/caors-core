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

依赖 Base、Platform、Memory、Containers、Core。executor_ref 为非拥有协议，必须活过投递与工作完成；工作为 move-only callable。submit 采用显式结果：接受后 executor 拥有工作，拒绝返回未消费工作；不得以 bool 隐藏所有权。接受工作包含执行与终止通知，二者只发生其一；异常捕获为可观察失败。队列满拒绝，不隐式阻塞。提交与关闭共享线性化状态 open→closing→closed；关闭后拒绝，drain 完成已接受工作，abort 明确终止未开始工作，运行中仅协作停止。回调不持锁，worker 禁止 join 自身。

manual_executor 由宿主 pump，固定批次；serial_executor 保证不并发执行，不承诺固定线程；thread_pool 固定 worker，初版共享队列，work stealing 需实测。timer_service 使用 steady_clock，定时到期仅代表可投递，取消与到期竞争只交付一次；定时目标关闭必须有失败通道。Web 单线程使用 manual_executor，不提供阻塞等待。队列若实现 SPSC/MPSC，明确生产者/消费者数量、内存序与回收；不默认无锁。

## Async

依赖 Base、Memory、Core、Execution。task<T> 冷启动、move-only、单消费者；启动前析构销毁帧，启动后由 scope/完成状态持有，不允许直接销毁运行中帧。协程帧分配使用显式资源协议，分配失败路径单独验证；资源长于帧。完成状态 pending→success/error/cancelled，CAS 或锁保护唯一终态；先发布结果再通知续体，回调不持锁。取消 token 为协作信号，取消请求不等于终态；注销等待或静止期规则明确。外部 completion_source 持有共享状态，最后 producer 消失而未完成则发布 broken completion 错误。

续体绑定 executor；不得假设提交必成功。采用已核对的 [v0.9.0 续体预约基线](../../records/2026-12-06-greenfield-p05.md)，由 CAORS 接纳并承诺投递回调的操作，在启动前取得预约。独立外部生产者可先启动，各等待者仅在需要挂起时向自己的执行器预约。普通队列容量固定，续体席位默认按需增长，也允许预热或显式固定容量。兑现已有预约无需再分配队列节点。Drain 必须兑现已接受预约并在约定执行环境恢复一次，Abort 明确终止渠道另行验证。预约失败时，尚未接纳的操作返回错误，等待独立生产者的协程在等待点收到失败，其他已登记的等待者继续有效。取消竞争与预约成本仍需专项验证。scope 关闭请求取消并等待全部子任务终态及回调退出；单线程使用异步 join/pump，不阻塞自身。when_all 等待全部收口，when_any 返回首个终态但其余任务仍归 scope 管理；timeout 请求取消，不提前销毁任务。异常以 exception_ptr 或专业错误传递。

## Jobs

依赖 Base、Memory、Containers、Core、Execution。graph_builder 构建不可变 DAG，freeze 检查节点/边、重复边、环与容量；提交实例持有 graph 与独立计数状态，handle 包含调度域与代数。节点状态 pending→ready→running→terminal；每条边仅消费一次，前驱完成的 release/acquire 或等价同步建立可见性。失败/取消默认跳过依赖后继，独立分支可继续，最终汇总失败；提交拒绝不得留下悬空计数。调度器关闭停止接纳并收口所有图；不能在受限 worker 内阻塞等待同池任务。并行 for 分块，空区间成功；reduce 明确分块合并顺序，浮点不保证跨平台确定性。worker scratch arena 由宿主/调度器管理，任务结束先析构对象再 reset，不允许结果借用 scratch。初版不依赖 Async，await_job 由 Integration。

验收 V-X01 submit/close 竞争、满载、拒绝归还、worker 自等待；V-X02 timer 取消与关闭、Web pump；V-A01 完成/取消/续体预约竞争、帧分配失败、scope 关闭；V-J01 DAG 环、失败传播、计数与可见性、拒绝收口；V-J02 scratch 寿命、parallel reduce、吞吐与尾延迟。续体预约与 Drain 的专项证据见 [P05-A 记录](../../records/2026-12-06-greenfield-p05.md)，上述各项的整体验收仍待执行。


### ADR-003
满队列→Closing/Drain→已接纳操作完成→预约兑现→续体恰好恢复一次→排空→Closed。固定线程执行器验证线程亲和，线程池验证执行环境而非同一 worker。独立完成通道仅作对照，不预设替换。
