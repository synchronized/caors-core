<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P05-A 满队列关闭时的协程恢复

## 基线与预约时机

基线为 [v0.9.0 的 56307670](https://github.com/synchronized/caors-core/tree/56307670)。实验分支从 `7868390b` 建立，该提交与标签在 `include/caors`、`src/caors`、Async 和 Execution 测试目录的内容相同。[实验提交 47f5ec0c](https://github.com/synchronized/caors-core/commit/47f5ec0c)仅增加测试和定向验证工作流。

- [有界队列](../../src/caors/execution/bounded_queue.cpp)分别管理普通席位和续体席位。取得席位时计入未完成工作；许可可以在关闭后消费一次，未使用的许可在销毁时归还。待办和在途工作排空后执行器进入 `stopped`。
- [定时服务](../../src/caors/execution/timer_service.cpp)在接管回调和发布定时任务前，向指定执行器预约席位。预约失败时保留调用方传入的回调。
- [外部完成源](../../include/caors/async/completion.h)登记生产者时尚未指定等待方的执行器。每个[结果等待者](../../include/caors/async/runtime.h)在需要挂起时分别预约。如果结果已就绪，等待可以同步完成。`scope::spawn()` 的初次入队成功也不能保证协程以后每个等待点都能取得新席位。

## 用例与判据

手动执行器配置一个普通席位、一个续体席位；固定线程池配置一个 worker、两个普通席位、一个续体席位。协程先等待尚未就绪的外部结果。手动执行器先轮询一次，线程池用同一 worker 上的后继任务建立屏障，确保等待者已挂起。再次预约得到 `full`，此时才放行外部生产线程开始工作。宿主填满普通队列并关闭执行器和运行时，通过第二道屏障允许生产者发布 41。

两种执行器均须保留被拒绝的普通工作项、拒绝新预约，并接受已有许可兑现的恢复工作。生产者发布后，重复发布取消须失败，等待者仍有一个活动操作。轮询或释放 worker 后，等待者在原执行器上恢复一次并得到 42。用协程参数独占的强引用观察帧销毁：结果句柄仍在时弱引用已失效，运行时活动操作归零，执行器到达 `stopped`。

反例将续体容量设为零。已登记的生产者可以独立完成；尝试等待未就绪结果的协程报告预约失败，帧得到释放。结果就绪后，另一个协程可在同一零续体容量执行器上直接取得结果。

## 复现与验证

构建 Release 目标 `caors_async_runtime_test`、`caors_execution_manual_executor_test` 和 `caors_execution_thread_pool_test`，运行同名模块的 CTest。直接给 Async 测试可执行文件传入 `"[p05]"` 可单独运行本批次的三个用例。Windows x64 MSVC 19.41 Release 的三组 CTest 全部通过，三个定向用例按 1–25 的种子打乱测试顺序，各运行 25 次，每轮 67 个断言全部通过。种子控制用例顺序，并发交错由屏障控制。[Linux GCC 14 Release 和 Clang 18 Release（启用 AddressSanitizer）](https://github.com/synchronized/caors-core/actions/runs/47638212586) 均通过三组 CTest 及全部 67 个定向断言。

## 取舍与未覆盖范围

建议保留现有一次性预约。对 CAORS 自己接纳且承诺异步回调的操作，在启动前预约；对已经独立运行的外部生产者，在各等待者挂起时判断是否可接纳。后一条与“启动前预约”覆盖哪些操作有关，待评审后更新契约。

本次验证 Drain。`close()` 结束新接纳，`request_cancel()` 单独请求协作取消。强制 Abort 的终态及恢复位置需要先确定语义；帧分配失败注入、跨实现的成本与尾延迟对照、带固定种子的交错压力仍需专项验证。这些事项影响完整 P05 验收。
