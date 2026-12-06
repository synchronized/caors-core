<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P05 续体预约、排空与协程寿命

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

构建 Release 目标 `caors_async_runtime_test`、`caors_execution_manual_executor_test` 和 `caors_execution_thread_pool_test`，运行同名模块的 CTest。在基线提交上给 Async 测试可执行文件传入 `"[p05]"` 可单独运行上述三个用例。Windows x64 MSVC 19.41 Release 的三组 CTest 全部通过，三个定向用例按 1–25 的种子打乱测试顺序，各运行 25 次，每轮 67 个断言全部通过。种子控制用例顺序，并发交错由屏障控制。[Linux GCC 14 Release 和 Clang 18 Release（启用 AddressSanitizer）](https://github.com/synchronized/caors-core/actions/runs/47638212586) 均通过三组 CTest 及全部 67 个定向断言。

## 默认增长与显式固定容量

[执行器实现及测试 0d7cb0f4](https://github.com/synchronized/caors-core/commit/0d7cb0f4)为手动执行器、串行执行器和线程池加入按需增长的续体席位。普通队列保持固定容量。构造方式及预约错误见该提交的 [Execution 接口参考](https://github.com/synchronized/caors-core/blob/0d7cb0f4/docs/reference/tasks.md#execution-手动执行器)。

- 仅设一个普通席位，依次启动 100 个协程并让它们挂起等待同一结果。关闭后发布结果，100 个协程均在宿主线程各恢复一次并释放帧。
- 串行执行器的本地与底层分别注入分配失败，已有许可保持有效；容量扩展后归还、再预约和关闭后的兑现均复用先前分配的存储。Jobs 在图提交途中遇到扩容失败会释放已持有的许可，原图可重试。
- 在线程池上从四个线程同时预约 160 个席位，关闭后全部兑现。另一个手动执行器在增长分配过程中收到关闭请求，拒绝本次新预约并排空先前预约。
- Windows x64 MSVC Release 的 Async、手动执行器、串行执行器、线程池、定时器和 Jobs 六组 CTest 均通过，每组重复 25 次通过。[Linux GCC 14 Release 与 Clang 18 Release（启用 AddressSanitizer）](https://github.com/synchronized/caors-core/actions/runs/47641398037)均通过相同六组测试及 Async 定向用例。

## 场景卸载与共享加载

[场景用例 b0734158](https://github.com/synchronized/caors-core/commit/b0734158)使用现有作用域、一次性续体预约和共享完成源。两个场景的脚本等待同一份资源，生产者登记在独立的资源管理作用域。测试分别控制结果发布与场景 A 撤回等待的先后顺序。

- 撤回先发生时，驱动游戏执行器后 A 的等待报告取消，管理任务汇合，脚本释放对场景对象的引用。此时资源与 B 仍在等待。销毁 A 后发布结果，B 取得 42。
- 结果先发布时，在游戏执行器轮询前请求取消 A，两个脚本均取得 42。两种顺序下都只投递应运行的续体，最后运行时活动数归零。
- 另一用例在固定线程池上用闩锁控制脚本检查取消令牌的时点。发出请求后作用域仍有活动任务，脚本抵达检查点、观察到请求并正常返回后才排空。

Windows x64 MSVC Release 上，Async 运行时 CTest 连续 25 次通过。单独运行 `caors_async_runtime_test "[scene]"`，两个用例共 67 个断言通过。[Linux GCC 14 Release 与 Clang 18 Release（启用 AddressSanitizer）](https://github.com/synchronized/caors-core/actions/runs/47645270533) 均通过六组专项 CTest 和 Async 的 `[p05]` 用例。

## 协程帧的资源与失败时机

[帧分配原型](https://github.com/synchronized/caors-core/commit/2f7fe463)在 `task<T>::promise_type` 接入分配和释放。普通任务选择 CAORS 默认资源，专用资源由协程的 `frame_resource` 形参选择。测试通过默认资源计数及显式探针观察动态分配。原资源、原块大小与对齐在帧被释放时必须匹配。

- 创建后直接销毁的普通任务归还默认资源的全部新增字节。业务用 PMR 形参保留自身用途。
- 挂起后正常恢复与取消都只释放一次。创建帧时注入 OOM，调用点收到 `std::bad_alloc`，作用域活动数及队列中的工作没有增加。分配成功后移动形参抛异常，也归还原块。
- 成员协程返回 64 字节对齐的值，在调用线程创建，在工作线程释放。用例检查返回值、释放线程及资源实收的大小与对齐。该对齐证据覆盖 promise 中的返回值。C++20 的帧分配接口未传入由任意局部变量决定的扩展对齐，本次未验证各编译器对这类局部变量的处理。[WG21 P2014R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2024/p2014r2.html)
- Windows x64 MSVC Release 的七组相关 CTest 各重复十次通过，覆盖跨 DLL 的 Async 帧测试。单独运行 `caors_async_runtime_test "[frame]"`，五个定向用例共 51 个断言通过。参数移动故障只在探针观察到实际分配后注入，相关测试见[提交 4c246425](https://github.com/synchronized/caors-core/commit/4c246425)。[Linux GCC 14 Release 与 Clang 18 Release（启用 AddressSanitizer）](https://github.com/synchronized/caors-core/actions/runs/47649189531) 均通过七组专项 CTest 与 Async 的 `[p05]` 用例。

## 交错压力与成本对照

[提交 de4f7a9b](https://github.com/synchronized/caors-core/commit/de4f7a9b) 使用种子 41、103、20261206，各运行 32 轮。每轮在一个普通席位的执行器上先挂起 32 个等待者，再填满普通队列。16 个等待者属于要取消的场景，另 16 个属于根作用域。三个线程分别发布共享结果、请求场景取消、关闭接纳。宿主线程同时按预算轮询。种子决定四个同步阶段中的动作位置与轮询预算，同阶段动作的具体先后由系统调度决定。失败定位使用种子、轮次、各动作阶段及等待者下标。

完成先于取消时全部取得结果，取消先于完成时场景等待者收到取消，同阶段允许两类结果。每个等待者都须在宿主执行器退出一次、释放帧，根作用域的等待者全部取得 42，普通工作也须运行一次。重复发布被拒绝，最终运行时、场景与执行器全部排空。每次运行覆盖 96 轮、3,072 个等待者。用 `caors_async_runtime_test "[interleaving]"` 可复现本组调度输入。

Windows x64 MSVC Release 的七组相关 CTest 各连续通过十次。[Linux GCC 14 Release 和 Clang 18 Release（AddressSanitizer）](https://github.com/synchronized/caors-core/actions/runs/47650899374) 均通过七组测试与 Async 的 P05 专项。GCC 另编译运行了基准自检。预约、宿主排空重试和独立完成通道的同机三轮对照及存储成本见[性能记录](../../benchmarks/results/2026-12-06-greenfield-p05-continuations.md)。

## 验收结论与适用范围

预约时机和容量策略已纳入 [Execution / Async 设计](../plans/greenfield/execution-async-jobs.md#async)。按需增长会保留峰值占用的块直到执行器销毁。对运行期间需要严格限制内存的子系统，可显式配置固定容量。

本版的场景卸载范围与重新评估强制终止的条件见[场景卸载契约](../plans/greenfield/execution-async-jobs.md#场景卸载)。强制 Abort 已移出本版验收范围。P05 原型按本版范围验收通过。保留原执行器的续体预约，默认按需增长，严格内存预算可显式选固定容量。满队列时让宿主边提交边轮询会在提交过程中运行其他工作，独立通道还需要额外的执行上下文。这两个代价均会改变游戏上层的调用约定。微基准仅覆盖同机单线程的队列机制，真实 I/O、跨线程唤醒及业务帧预算应由对应负载另行测量。
