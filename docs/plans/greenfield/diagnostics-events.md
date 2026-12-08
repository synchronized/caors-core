---
document_id: caors.greenfield.diagnostics-events-design
version: "0.07"
design_status: candidate
implementation_status: in_progress
validation_status: partially_validated
updated: 2026-12-07
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Diagnostics / Events 详细设计

## Diagnostics

依赖 Base、Memory、Containers、Core；不依赖 Execution/Events。logger → sink；trace/counter 独立；collector 可共享预分配缓冲。日志记录含级别、类别、单调时间、线程标识、文本；线程标识使用 STL，不引入 Platform 直接依赖。sink 同步消费借用记录，不得保留视图；异步持有必须复制到自身资源。格式化仅在级别启用后执行。trace zone 成对开始结束，线程迁移需显式关联 ID，不假定栈式 zone 可跨线程。计数器溢出饱和并标记；快照不保证全局一致。

初版 sink 配置只在静止期修改；回调 noexcept，外部异常捕获并计数；不得持内部锁调用 sink。预分配有界缓冲满时丢弃并计数，不阻塞实时生产者；消费由宿主主动推进，不自建线程池。重入保护按线程及 collector 域，递归事件丢弃。Crash 路径仅提供最小记录契约，不保证信号安全或完整 dump。无观测器不分配、不格式化；不承诺零指令成本。

验收 V-O01 禁用路径分配数、满载丢弃、重入；V-O02 sink 静止注销、异常、线程安全；V-O03 时间戳及 zone 配对。

## Events

依赖 Base、Memory、Containers、Core、Identity；不依赖 Execution/Async。signal/connection 为同步层，dispatcher/event_queue 为主动推进层。signal 默认单线程或外部同步；连接持有弱控制状态，signal 销毁后断开无操作；scoped_connection move-only 自动断开，不阻塞等待。普通 connection 是否自动断开：否，显式 disconnect。订阅按注册顺序；emit 开始固定本轮订阅集合，新增下轮可见，已断开的未调用订阅跳过；嵌套 emit 建立独立快照。回调可断开自己；状态延迟回收至在途调用结束。禁止在 emit 内销毁 signal 外壳，除非实现证明状态独立。同步异常传播并停止本轮，RAII 清理在途计数。

dispatcher 按类型身份路由，跨模块事件类型须显式共享登记；队列拥有 payload，借用不得跨 enqueue。drain 固定开始时的批次，新事件下轮处理；容量满拒绝并归还未接受 payload。默认单消费者，跨线程 enqueue 若提供则独立同步队列；不得持锁调用订阅者。队列回调异常记录为 drain 失败，剩余未处理事件保留顺序，失败事件不自动重试。关闭拒绝新事件，宿主选择 drain 或 discard 并明确析构线程。跨执行器投递由 Integration。

验收 V-E01 增删/嵌套/异常、连接晚析构；V-E02 队列批次、满载、关闭、跨模块类型；V-E03 回调代码卸载前清理。
