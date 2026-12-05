<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Tasks

本文档说明 CAORS 任务调度模块的当前边界。内置后端使用 C++20 标准库线程、互斥锁和条件变量，
公共接口提供 move-only `task`、轻量 `executor`、同步 `inline_executor()` 工厂、单线程
`execution_context`、固定线程数 `thread_pool` 和轻量 `request` 状态句柄。

## Execution 手动执行器

包含 `caors/execution/manual_executor.h`。`execution::manual_executor{4, 2}` 在构造时为四个普通任务和两个续体分别准备席位。可向多个生产者传递 `execution::executor_ref{executor}`；宿主负责执行器、借用资源及目标代码的寿命。

- **提交与重试**。使用 `work_item` 保存可移动的无异常回调。`ref.try_post(std::move(item))` 成功后移交任务。返回 `submit_error::full` 时可以保留同一个 `item`，等队列腾出席位后重试。`closed` 表示停止接纳，`invalid` 表示空任务。
- **轮询**。宿主调用 `poll()`、`poll_n(count)` 或 `poll_for(duration)` 执行本轮开始时已入队的任务。各任务按发布顺序执行，回调中新投递的工作留到下轮。并发或重入轮询返回零。时间预算在每个任务开始前检查。
- **预留与关闭**。在启动外部操作前调用目标执行器的 `reserve_continuation()`。获得的只移动许可可投递一次，也可析构归还。普通队列已满或已经 `close()` 时，已有许可仍能投递有效任务。关闭后宿主继续轮询，直至 `state() == executor_state::stopped`；未使用的许可、正在发布或执行的任务均会推迟排空。销毁前必须结束所有并发访问，排空任务并归还许可。

[公开接口](../../include/caors/execution/manual_executor.h) · [重试与关闭用例](../../tests/execution/manual_executor/manual_executor_test.cpp)

## Execution 线程池

`execution::thread_pool` 接受 `thread_pool_options`。指定后台线程数、普通队列容量、续体容量和长期内存资源；可选的 `thread_name` 给 worker 设置调试名称，最多使用 15 字节的完整 UTF-8 前缀。任务按发布顺序出队，多个 worker 的执行和完成顺序取决于调度。

```cpp
using namespace caors::execution;
thread_pool pool{{.worker_count = 2, .queue_capacity = 64, .continuation_capacity = 4}};
executor_ref background{pool};
```

普通提交的重试和预留续体的用法与手动执行器相同。容量限制计入已接纳、正在发布或等待出队的任务。worker 取走任务后，普通席位可供生产者重用；直到回调执行完且捕获对象析构，该任务才算排空。

- 任意线程均可调用 `close()`，包括正在执行回调的 worker。关闭后仍须兑现或释放先前获得的续体许可。
- 池外线程调用 `join()` 会关闭线程池，等待全部工作排空和所有 worker 退出，然后返回 `true`。本池 worker 调用会立即返回 `false`，池的状态与原先一致。析构也会关闭并等待，宿主应先安排好外部许可的归还，随后在池外销毁对象。
- 跨执行器使用时，应先在目标处取得所需的续体许可。若主线程持有许可或负责轮询另一个执行器，应先驱动这些操作，再阻塞等待线程池退出。
- 单线程 Web 可用 `thread_pool::supported()` 判断后台线程可用性，并以 `manual_executor` 驱动任务。

[线程池接口](../../include/caors/execution/thread_pool.h) · [并发与关闭用例](../../tests/execution/thread_pool/thread_pool_test.cpp)

## Execution 串行执行器

当多个回调要依次修改同一份游戏状态时，可用 `execution::serial_executor` 借用已有线程池或手动执行器。每个实例按任务的发布顺序运行回调，前一个回调及其捕获对象析构结束后才运行下一个。不同回调可以在不同 worker 上执行；需要固定主线程时，以主线程轮询的 `manual_executor` 为底层。

```cpp
using namespace caors::execution;
thread_pool pool{{.worker_count = 2, .queue_capacity = 16, .continuation_capacity = 2}};
serial_executor edits{executor_ref{pool}, 4, 1};
```

- 普通投递同时受本地容量和底层容量限制。返回 `full` 或 `closed` 时，调用方保有原任务。每项任务对应一次底层调度，所以手动执行器的轮询预算同样适用。
- `edits.reserve_continuation()` 成功时已在两层分别预留一个席位。即使随后关闭两层，持有者仍能兑现一次回调；放弃许可会归还两层席位。
- `edits.close()` 只关闭该串行执行器。宿主应保持底层运行，等 `edits.state() == executor_state::stopped` 并结束并发访问后再销毁它。多个串行执行器可共享同一底层，各自独立排空。

[串行执行器接口](../../include/caors/execution/serial_executor.h) · [顺序、重试与关闭用例](../../tests/execution/serial_executor/serial_executor_test.cpp)

## Execution 执行上下文

包含 `caors/execution/current.h`。在三个内置执行器的工作项中，`current_executor()` 返回当前执行器的借用句柄，直到工作项及其捕获对象析构完毕。嵌套执行期间返回最内层执行器，退出该层后恢复外层。工作项外返回空值。投递目标仍由调用方显式指定。

`current_worker()` 返回当前 Execution 线程池及从零开始的 worker 编号。从池内的串行回调调用 `manual.poll()` 时，两层回调看到相同的池和编号，手动回调看到的执行器则是 `manual`。主线程自行轮询时也能查到手动执行器，此时 worker 为空。宿主与模块链接同一份 CAORS 共享库时，共用该线程的上下文。

[查询接口](../../include/caors/execution/current.h) · [嵌套执行与跨模块用例](../../tests/execution/current/host.cpp)

## Execution 定时器

`execution::timer_service timers{64}` 为最多 64 项在途定时任务预留存储。用 `timers.schedule_at(deadline, executor_ref{target}, std::move(item))` 安排一次回调，截止时间使用 `std::chrono::steady_clock`。接纳时同时取得目标的一个续体席位，因此目标须配置续体容量。返回 `submit_error::full` 或 `closed` 时，调用方仍持有任务。

- **到期**。服务把工作项投递给指定的执行器。目标关闭后仍能接收先前预留的投递。手动执行器需要另行调用 `target.poll()` 运行回调。
- **取消**。`timers.cancel(handle)` 返回 `true` 表示取回了待调度任务并归还许可，回调不会运行。若到期方已经取走任务，即使目标尚未执行回调，取消也返回 `false`。句柄只在原服务存活期间使用。当前实现使用最小堆调度到期任务，按句柄取消需要线性时间。
- **驱动**。原生后台线程等待最近的截止时间，更早的任务入队会将其唤醒。单线程 Web 宿主每轮先调用 `timers.poll(limit)` 投递最多 `limit` 项，再按帧预算轮询目标执行器。未来截止时间不会阻塞轮询。
- **关闭**。`timers.close()` 停止接纳并取消仍待调度的任务。已经取走的任务可继续投递。宿主应先结束对定时服务的并发访问并销毁服务，再完成目标执行器的排空和销毁。用来保存工作项的资源和回调代码须活过工作项。

[定时器接口](../../include/caors/execution/timer_service.h) · [原生到期与取消用例](../../tests/execution/timer_service/timer_service_test.cpp) · [Web 分批轮询](../../tests/web/platform_test.cpp)

## 定位与适用范围

`executor` 是任务提交的公共抽象，与 `task`、request 和协程适配共同表达任务提交和完成。
`executor` 不绑定内置线程池；资源异步流程也可使用宿主提供的调度上下文。公开接口仍遵循项目的
[alpha 稳定性政策](api-stability.md)，这里的定位不构成 API 或 ABI 冻结承诺。

内置 `thread_pool` 与 `execution_context` 定位为基础调度后端，提供一般后台工作与调用线程驱动的完成队列。
当前尚未完成新后端的真实业务负载与长期运行验证；实际已执行的功能回归、并发与关闭测试见
[实现验收记录](../records/2026-10-19-v0.2.0-host-integration.md#当前实现验收结论)。
测试通过说明这些场景已有覆盖，不代表吞吐、尾延迟、容量或长期稳定性已经满足任意宿主的上线要求。
旧 Asio 基线也不能作为当前标准库后端的性能结论。

| 使用场景 | 选择与接入方式 |
| --- | --- |
| 一般后台计算或同步资源读取，任务数量与耗时可控 | 使用内置 `thread_pool`，按负载选择 worker 数量 |
| 主线程或资源 cache 所属线程执行完成回调 | 使用 `execution_context`，由所属线程在适当时机主动 `drain()` |
| 宿主已有线程池、作业系统或完成队列 | 优先通过[外部 executor](#外部-executor)适配，保持宿主的调度和关闭策略 |
| 需要容量限制、背压、优先级或延迟约束 | 由宿主实现相应调度策略并验证，再通过外部 executor 接入 |

正式业务采用内置后端时，应使用自己的任务规模、阻塞比例和回调节奏验证队列积压、内存占用、完成延迟与关闭耗时。
内置后端作为现有公共能力维护，其正式业务适用性应由宿主实测确定。

### 内置后端的调度限制

- 队列没有可配置的容量上限或背压机制。持续投递快于消费时，等待任务及其捕获对象会持续占用内存，
  最终可能分配失败；调用方需要控制在途任务量。
- `thread_pool` 使用固定 worker 数量。长时间阻塞的任务会占用 worker，增加其后任务的等待时间；
  需要隔离不同负载或控制优先级时，应使用宿主调度策略。
- `execution_context` 不创建执行线程。所属线程未及时运行队列时，完成回调会积压；快照批次也不提供每帧耗时预算。
- 不提供 work stealing、优先级、定时器或平台异步 I/O；也不承诺实时调度或确定的尾延迟。
- 关闭、任务丢弃与生命周期仍须满足下文各接口契约；换用外部后端不会自动取消这些约束。

## 设计目标

当前已覆盖：

- `tasks::task`：move-only 任务包装器，可保存 move-only lambda，任务 callable 可以返回 `void` 或
  `caors::error`。
- `tasks::executor`：一个指针大小的可复制调度句柄，通过 `post(task)` 提交任务。
- `tasks::inline_executor()`：返回提交后在调用线程立即执行的轻量 executor，用于测试、确定性执行和
  同步 fallback。
- `tasks::execution_context`：由调用方驱动 `run()` / `poll()` / `drain()` 的单线程执行上下文。
- `tasks::thread_pool`：固定线程数后台执行上下文，析构默认 drain 已入队任务。
- `tasks::request`：提交任务后的共享状态句柄，覆盖 queued/running/completed/failed/cancelled 和错误查询。
- `task`、control block、排队节点和 worker 数组使用指定的长期 `memory_resource`；标准库线程及同步原语的系统内部资源不计入该资源。

当前不会包含：

- work stealing、fiber、任务图或平台异步 IO。
- 优先级、阻塞等待、取消传播、进度和任务返回值保存。
- 任务异常诊断保存。
- 聚合 `execution_context::drain()` 中每个任务返回的错误。

是否扩展这些能力由具体需求和验证结果决定，不在此承诺实现时间。

## 第一阶段边界

任务模块当前只提供“能提交、能执行、能回主线程、能查询请求状态”的基础能力。它不是通用游戏引擎
scheduler，也不是完整作业系统：

- 不做 work stealing。当前没有细粒度任务图和大量短任务场景，固定线程池更容易验证生命周期和停止边界。
- 不做 fiber。C++20 coroutine 适配由显式头 `caors/tasks/coroutine.h` 提供。
- 不做任务图。资源依赖闭包和预加载顺序目前由资源数据库管理，任务层只负责执行单个 callable。
- 不实现平台异步 IO，文件与网络服务由宿主提供。
- 不做强制取消。`request::cancel()` 只改变请求状态，不中断正在运行的线程或 callable。

后续只有在资源导入、热重载、编辑器工具或大量后台作业暴露出明确需求后，才会继续评估优先级、等待 API、
进度聚合、任务图或更复杂的线程池策略。

## 命名空间和头文件

任务模块定义位于 `caors::tasks` 命名空间：

- `tasks::task`
- `tasks::executor`
- `tasks::external_executor` / `tasks::external_executor_context`
- `tasks::inline_executor()`
- `tasks::execution_context`
- `tasks::thread_pool`
- `tasks::shutdown_mode`
- `tasks::request`
- `tasks::request_status`
- `tasks::submit_request()`

任务模块不再向根命名空间导出低层别名。任务、执行器、执行环境和请求状态统一通过
`caors::tasks::...` 使用，避免根命名空间承担运行期调度组合件。

公共头文件：

- `caors/tasks/task.h`
- `caors/tasks/executor.h`
- `caors/tasks/external_executor.h`
- `caors/tasks/execution_context.h`
- `caors/tasks/thread_pool.h`
- `caors/tasks/request.h`
- `caors/tasks.h`

## task

`task` 是 move-only 包装器，内部通过类型擦除保存 callable。callable 可以返回 `void`：

```cpp
caors::tasks::task current{[] {
  // 执行同步任务。
}};

caors::error status = current.run();
```

也可以返回 `caors::error`：

```cpp
caors::tasks::task current{[] {
  return caors::error{};
}};
```

需要使用指定内存资源时，把 resource 放在第一个参数：

```cpp
caors::tasks::task current{resource, [] {
  // 大型或不能无异常移动的目标使用指定资源。
}};
```

需要注意：

- 空任务调用 `run()` 会返回 `errc::invalid_argument`。
- `task` 通过 Core 的 `unique_function` 保存目标。小型且可无异常移动的目标内联，其他目标借用任务指定的资源。多线程投递时，共享资源须支持相应的并发分配与释放。手动队列和线程池在队列锁外构造、移动和销毁任务目标。
- `task` 不捕获 callable 抛出的异常；需要异常隔离时在 callable 内部处理，或由后续具体 executor 策略处理。
- `task` 可以重复执行，但 callable 是否适合重复执行由调用方保证。

## executor

`executor` 是不拥有执行上下文的轻量句柄。复制句柄不会复制线程或队列；执行上下文销毁后，仍存活的
句柄会安全失效，后续 `post()` 返回 `errc::frozen`：

```cpp
caors::tasks::execution_context context;
caors::tasks::executor executor = context.get_executor();

executor.post(caors::tasks::task{[] {
  // 由 context.run() 或 context.poll() 执行。
}});

context.poll();
```

`inline_executor()` 返回确定性同步执行句柄：

```cpp
caors::tasks::executor executor = caors::tasks::inline_executor();

auto status = executor.get_executor().post(caors::tasks::task{[] {
  // 在 post 调用线程立即执行。
}});
```

## request

`request` 是任务提交后的共享状态句柄。它不保存任务返回值，只保存状态和错误；多个 `request` 副本共享
同一状态，可跨线程查询。取消 running 请求不会中断 callable，且 callable 随后的完成或失败不会覆盖
cancelled 状态：

```cpp
caors::tasks::thread_pool pool{2};
caors::tasks::executor executor = pool.get_executor();

caors::tasks::request request =
    caors::tasks::submit_request(executor, caors::tasks::task{[] {
      return caors::error{};
    }});

if (request.done()) {
  caors::error status = request.result();
}
```

状态语义：

- `queued`：请求已创建，任务尚未开始执行。
- `running`：任务正在执行。
- `completed`：任务返回成功。
- `failed`：任务返回错误，或 executor 拒绝提交。
- `cancelled`：请求已取消。

常用入口：

- `submit_request(executor, task, resource)`：提交带状态的任务请求。同步 executor 可能在返回前完成请求。
- `request::make()` / `request::make_completed()` / `request::make_failed()`：创建手动状态句柄，供上层系统组合。
- `status()` / `done()` / `completed()` / `failed()` / `cancelled()`：非阻塞状态查询。
- `result()`：completed 返回成功；failed 返回失败错误；queued/running 返回 `core / pending`；cancelled 返回
  `core / cancelled`。
- `cancel()`：queued/running 状态可取消；已经开始执行的任务不会被强制中断，但后续完成不会覆盖 cancelled。

需要注意：

- `request` 不提供阻塞等待。等待、轮询组、超时和协程适配后续再补。
- `request` 不保存任务返回值。需要值结果时应由上层 request 类型或业务状态保存。
- 当前只提供“协作式取消状态”，不会把取消信号传入 callable，也不会中断正在运行的线程。
- 当启用异常时，`submit_request()` 包装层会把逃逸异常转换为 `core / backend_failure`。

## thread_pool

`thread_pool` 拥有固定数量的后台 worker，并通过轻量 executor 暴露提交入口：

```cpp
caors::tasks::thread_pool pool{2};
caors::tasks::executor executor = pool.get_executor();

executor.post(caors::tasks::task{[] {
  // 在后台 worker 中执行。
}});

pool.shutdown(caors::tasks::shutdown_mode::drain);
```

常用入口：

- `thread_pool(thread_count, resource)`：创建固定数量 worker。`thread_count == 0` 时使用默认线程数。
- `get_executor()`：取得可复制的任务提交句柄。
- `executor::post(task)`：提交任务。空任务返回 `errc::invalid_argument`，关闭后返回 `errc::frozen`。
- `shutdown(shutdown_mode::drain)`：停止接收新任务，执行完已经入队的任务后退出 worker。
- `shutdown(shutdown_mode::cancel)`：停止接收新任务，丢弃尚未开始执行的任务，当前正在执行的任务继续完成。
- `pending()`：查询尚未开始执行的任务数量。
- `thread_count()`：查询 worker 数量。

需要注意：

- 析构会自动执行 `shutdown(shutdown_mode::drain)`。
- 不得从该线程池正在执行的任务内部调用 `shutdown()` 或销毁线程池；关闭操作需要等待 worker 退出。
- `thread_pool` 自身不保存每个任务的返回错误；需要状态时使用 `submit_request()` 包装任务。
- 当启用异常时，worker 会捕获逃逸异常以避免后台线程终止进程，但当前不会保存异常信息。
- `shutdown(cancel)` 不是强制中断；已经开始执行的任务仍会跑完。
- 宿主对象状态不应在后台 worker 中被隐式修改。

## execution_context 手动 pump

后台线程通过轻量 executor 投递，拥有线程通过 `drain()` 执行完成回调：

```cpp
caors::tasks::execution_context completions;
caors::tasks::executor completion_executor = completions.get_executor();

completion_executor.post(caors::tasks::task{[] {
  // 在主线程 drain 时执行。
}});

std::size_t count = completions.drain();
```

需要注意：

- 后台线程可以调用 executor 的 `post()`；`drain()` 和 `clear()` 由拥有该执行环境的线程调用，且不得彼此并发。
- `drain()` 开始后新增的任务会留到下一次 `drain()`。
- `clear()` 丢弃尚未开始的任务，并保留后续继续投递和执行的能力。
- `drain()` 会在 context 因上一轮耗尽而 stopped 时自动 restart；`poll()` 保留显式 stop 边界。
- `drain()` 返回执行数量，不聚合任务返回的错误。需要错误传播时，应把错误写入调用方自己的 request 状态。

## coroutine 调度适配

显式包含 `caors/tasks/coroutine.h` 后，可以用 `schedule(executor)` 将当前 C++20 coroutine 切换到指定
执行目标：

```cpp
caors::error status = co_await caors::tasks::schedule(executor);
if (status) {
  co_return status;
}
```

- `schedule()` 只切换执行目标，不定义新的 coroutine 返回类型，也不替代共享 `request` 状态。
- executor 拒绝提交或在执行前销毁时，coroutine 会恢复并获得相应错误；销毁仍在等待的 coroutine frame
  后，排队 handler 不会再次恢复该 frame。
- 调度共享状态使用目标 executor 的长期 `memory_resource`，不使用 TLS scratch；任务完成或等待方
  提前销毁后会归还该资源。

需要让运行时管理 coroutine frame 时，使用 error-only `async_operation` 和 `spawn()`：

```cpp
caors::tasks::async_operation load(caors::tasks::executor worker) {
  if (caors::error status = co_await caors::tasks::schedule(worker)) {
    co_return status;
  }
  co_return caors::error{};
}

caors::tasks::request request = caors::tasks::spawn(main_executor, load(worker_executor));
```

- `spawn()` 返回现有共享 `request`，并维护 queued、running、completed、failed 和 cancelled 状态。
- 提交失败或 executor 在执行前销毁时，frame 会被释放并保存对应错误。
- 允许异常的构建会把未处理异常转换为 `core / backend_failure`。
- 取消 queued 请求会在启动点销毁 frame；取消 running 请求仍是协作式取消，不会强制销毁正在运行或
  挂起的 coroutine。
- coroutine frame 在调用 `spawn()` 前已经分配，当前由编译器默认分配器管理；自定义长期资源将在
  allocator 适配批次处理。
- 关闭异常时，当前 CAORS 原生 coroutine 适配仍通过 `caors::error` 表达业务失败；此时不存在逃逸
  异常转换路径。该模式已在 Windows Clang `-fno-exceptions` 下完成编译探针，其他编译器组合仍需
  在完整构建矩阵中验证。

多个 coroutine 可以非阻塞等待同一个共享 request：

```cpp
caors::error status = co_await caors::tasks::async_wait(request);
```

- 请求进入 completed、failed 或 cancelled 时恢复全部等待者，并返回 `request::result()`。
- 已经终止的请求不会挂起 coroutine。
- 等待者在释放 request 状态锁后恢复，因此恢复的 coroutine 可以安全查询或再次组合 request。
- `async_wait()` 本身不改变取消传播语义；取消等待方的 running request 不会自动取消被等待的 request。
- 每个等待操作的辅助状态使用被等待 request 的长期 `memory_resource`，终止或销毁等待方后释放。

## 应用策略边界

tasks 只提供通用调度与请求组合，不接管资源缓存、文件来源或资产依赖。
下游可以用宿主 executor 和 execution_context 调度自己的加载逻辑，线程与对象状态由宿主约束。

## 外部 executor

宿主已有调度系统时，优先复用其工作队列与所属线程完成队列，避免额外维护一套独立线程池。
`tasks::external_executor` 将共享拥有的 `external_executor_context` 适配为普通 executor。
宿主实现 `post(task)` 和 `close()`，接口不绑定具体后端；可分别为宿主线程池和所属线程完成队列创建适配器。
`post` 接管任务，成功后必须执行或销毁，拒绝后不得执行。`close` 必须封闭队列并排空/销毁已接受任务，
与投递并发时仍保证协议；不在自己的工作任务中阻塞等待自身关闭。允许同步 inline 执行，需支持重入。
适配器不持锁调用宿主；允许异常的构建将投递中的 `std::bad_alloc` 转换为 `out_of_memory`，
其余投递异常转换为 `backend_failure`。

所有者关闭后，晚存活的 executor 返回 `frozen`。上下文由共享所有权保活，资源和模块必须覆盖其全部寿命。
`submit_request()` 或资源加载的排队任务被丢弃时会进入失败终态，错误为 `cancelled`；
这与显式取消后的 cancelled 状态有区别。拒绝投递保留原始错误，终态只通知一次。
资源 cache 的提交线程约束保持有效；宿主应将 completion executor 绑定到 cache 所属线程。

完整示例见 [external_executor.cpp](../../examples/tasks/external_executor.cpp)。
