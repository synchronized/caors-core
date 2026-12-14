<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Diagnostics 日志与追踪

在 `caors/diagnostics/counter.h` 中，`caors::gauge::set` 覆盖当前无符号读数，`caors::peak::observe` 仅提升峰值。两者用 `snapshot()` 读取，初值为零。可并发采样，读数不用于同步业务数据。累计事件继续使用 `caors::diagnostics::counter`。

宿主链接 `caors::diagnostics`，从 `caors/diagnostics/logger.h` 接入同步日志。接收端实现 `log_sink::write(const log_record&)`。记录包含级别、单调时钟时间戳、生产线程 ID，以及仅在回调中有效的类别和正文视图。多个线程可以向同一个 logger 写入，因此同步接收端也须支持并发。配置、注销及销毁由宿主在所有写入退出后执行。

```cpp
using namespace caors::diagnostics;
log_buffer buffer{256, 64 * 1024}; // 256 条，每条类别与正文合计最多 256 字节。
logger log;
log.set_sink(&buffer, log_level::info);
log.write(log_level::debug, "frame", [&] { return describe_frame(frame); });
log.write(log_level::info, "game", [] { return "ready"; });
buffer.drain(editor_console); // 由宿主选择时机，editor_console 实现 log_sink。
```

通过回调传入格式化操作。未配置接收端或低于阈值时直接返回。同线程调用同一接收端时，递归写入在格式化前丢弃；不同接收端可嵌套。查看该 logger 的 `reentrant()` 和 `failures()` 可区分递归与外部回调异常。

`caors/diagnostics/log_buffer.h` 提供可选的有界接收端。构造时从指定 PMR 预分配槽位和文本空间。多生产者尝试加锁，遇到竞争、槽位用尽或类别与正文超预算时整条丢弃；`dropped()` 统计三者总数。单消费者 `drain()` 按入队顺序处理入口时已有的批次，调用外部接收端时释放锁。在途槽位计入容量，回调期间其他线程接纳的新记录留到下轮。消费回调异常记入缓冲的 `failures()`，继续处理下一条。所有丢弃与失败计数均饱和。

卸载插件前先停止生产并等待在途调用退出，注销指向插件的接收端，结束所有使用插件接收端的 drain，再卸载。缓冲中已接纳的记录拥有自己的文本副本。

## 把分配事件写入日志

游戏可链接 `caors::memory_diagnostics`，包含 `caors/integration/memory_diagnostics.h`，只观察使用指定调试资源的分配。

```cpp
caors::diagnostics::log_buffer buffer{256, 64 * 1024};
caors::diagnostics::logger log;
log.set_sink(&buffer, caors::diagnostics::log_level::debug);
caors::memory::debug_tracking_resource assets;
caors::integration::set_memory_logger(assets, &log);
// 将 assets 交给加载器。等所有使用它的线程退出分配和释放操作后注销。
caors::integration::set_memory_logger(assets, nullptr);
```

一次成功的 32 字节、16 字节对齐分配会写入 `memory` 类别的 `allocate bytes=32 alignment=16`，归还时写入 `deallocate bytes=32 alignment=16`。低于日志阈值时跳过格式化。给日志缓冲选择独立于被观察资源的存储；宿主可分别查询资源的 `dropped_events()` 和缓冲的 `dropped()`，区分观察器递归抑制与日志写入丢弃。[安装消费用例](../../tests/installed_package/components/memory_diagnostics.cpp)

## 追踪任务和游戏作用域

宿主链接 `caors::execution_diagnostics`，包含 `caors/integration/execution_diagnostics.h`。下面的 `sink` 是宿主实现的 `diagnostics::trace_sink`。只给手动执行器安装观察器，就能看到这条队列实际运行的每个工作项。游戏还可在任务内部标记更细的区间。

```cpp
using namespace caors;
integration::execution_trace observer{sink, "game-thread"};
execution::manual_executor main{4};
main.set_work_observer(&observer);
auto accepted = main.try_post(execution::work_item{[&]() noexcept {
  diagnostics::scoped_zone zone{&sink, "update"};
  update_game();
}});
main.close();
main.poll();
main.set_work_observer(nullptr);
```

这次投递成功时，接收端的 `write(const trace_event&)` 先收到 `update`，再收到包含它的 `game-thread`。每条记录都带名称、单调时钟的起止时间和执行线程 ID。计时从开始调用工作项到调用返回，排队等待和随后销毁捕获对象的时间均排除。被拒绝的工作没有记录，关闭后兑现的预留续体照常记录。

手动执行器、串行执行器和线程池均支持 `set_work_observer`，默认关闭；关闭时跳过任务计时。宿主在静止期安装或注销，销毁观察器前须排空在途工作。名称和接收端须活过观察器或作用域。线程池可从多个 worker 同时调用同一个接收端；回调在队列锁外同步执行，耗时会推迟该线程处理后续工作。同线程重入同一接收端会丢弃记录，启用异常时会隔离接收端异常，分别用 `reentrant()`、`failures()` 查看饱和计数。

单独使用 `scoped_zone` 可链接 `caors::diagnostics` 并包含 `caors/diagnostics/trace.h`。区间必须在同一线程创建和结束，支持提前返回和异常展开；不要让它跨越可能换线程的协程挂起点。

## 累计事件次数

包含 `caors/diagnostics/counter.h` 即可在任务生产端累计丢弃次数，编辑器按需读取。每个计数器初值为零，可由多个工作线程并发累加；宿主决定计数覆盖的生命周期。

```cpp
caors::diagnostics::counter dropped_jobs;
// 每次提交被拒绝时调用；批量丢弃可用 add(count)。
dropped_jobs.add();
const auto drops = dropped_jobs.snapshot();
```

`drops.value` 是 64 位无符号数。恰好达到最大值时仍是精确计数；再加一个正数后，读数保持最大值，`drops.overflowed` 持续为真。一次快照只对应这一个计数器。
