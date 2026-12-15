<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Diagnostics 日志与追踪

在 `caors/diagnostics/counter.h` 中，`caors::gauge::set` 覆盖当前无符号读数，`caors::peak::observe` 仅提升峰值。两者用 `snapshot()` 读取，初值为零。可并发采样，读数不用于同步业务数据。累计事件继续使用 `caors::counter`。

宿主链接 `caors::diagnostics`，从 `caors/diagnostics/logger.h` 接入同步日志。接收端实现 `log_sink::write(const log_record&)`。记录包含级别、单调时钟时间戳、生产线程 ID，以及仅在回调中有效的类别和正文视图。多个线程可以向同一个 logger 写入，因此同步接收端也须支持并发。配置、注销及销毁由宿主在所有写入退出后执行。

```cpp
using namespace caors;
log_buffer buffer{256, 64 * 1024}; // 256 条，每条全部文本合计最多 256 字节。
logger log;
log.set_sink(&buffer, log_level::info);
log.write(log_level::debug, "frame", [&] { return describe_frame(frame); });
log.write(log_level::info, "game", [] { return "ready"; });
buffer.drain(editor_console); // 由宿主选择时机，editor_console 实现 log_sink。
```

通过回调传入格式化操作。未配置接收端或低于阈值时直接返回。同线程调用同一接收端时，递归写入在格式化前丢弃；不同接收端可嵌套。查看该 logger 的 `reentrant()` 和 `failures()` 可区分递归与外部回调异常。

## 频道和路由

宿主在启动时保留路由的强引用。其他文件可以各自声明静态频道，调用处无需传入服务对象。

```cpp
#include "caors/diagnostics/log_route.h"

static constexpr caors::logger frames{"render.frame"};

int main() {
  auto route = std::make_shared<caors::log_route>(
      std::make_shared<caors::console_sink>(), caors::log_level::info);
  caors::set_default_log_route(route);
  frames.info("frame {} submitted", 42);
  frames.debug_lazy([] { return "skipped"; });
  frames.write({.level = caors::log_level::warning, .category = "gpu", .text = "busy"});
  caors::set_default_log_route({});
  return route->close() ? 0 : 1;
}
```

`logger` 默认构造时只使用显式配置的同步接收端。由静态频道构造时，未设置独立接收端则使用默认路由。
只需要频道的轻量入口可用 `log_emitter`。动态频道用 `bound_logger`，路由过期后停止写入。
三个入口共用下列调用方式。

- `trace`、`debug`、`info`、`warning`、`error` 和 `critical` 按级别发射。默认阈值为 debug。critical 使用 fatal 级别，程序继续执行。
- `enabled(level)` 只查询当前状态。开销大的操作放入对应的 `*_lazy` 零参数回调，过滤、关闭或重入时跳过。回调返回字符串或本次发射期间有效的视图。
- `write(level, "id {}", id)` 或 `format(message, "id {}", id)` 在编译期检查占位符数量，支持顺序 `{}`、转义 `{{` 与 `}}`。整数、浮点数、布尔值、窄字符和字符串可直接传入。宽度、精度、自定义类型等用已有的格式化回调。运行时原文使用 `write_text` 或 `write(log_message)`，不解析花括号。
- 级别快捷方法及字面量格式串记录 `site.file`、`site.function` 和 `site.line`，文件只取末段。结构化消息可以显式指定位置。`source` 仍表示业务来源。默认路由的异常与重入计数由该路由提供。
- `console_sink` 同步写入标准错误流。跨线程消费可使用下方缓冲，槽预算须计入文件名和函数名。元数据超限时即使允许截断正文也会丢弃整条记录。

`caors/diagnostics/log_route.h` 提供静态入口和绑定入口。宿主持有路由，
路由持有共享接收端。入口只在一次调用期间取得强引用，不在内部锁中执行格式化器和接收端。

```cpp
using namespace caors;
static constexpr log_emitter frame{"render.frame"};
auto records = std::make_shared<log_buffer>(256, 65536, log_overflow::truncate_utf8);
auto route = std::make_shared<log_route>(
    records, log_level::warning, caors::vector<channel_filter>{{"render", log_level::info}});
set_default_log_route(route);
bound_logger upload{"render.upload", route};
frame.write({log_level::info, "timing", "main", {42, 3}}, [] { return "ready"; });
upload.write_text({log_level::warning, "resource"}, "pending");
```

静态入口只借用静态频道字面量，每条消息跟随当前默认路由。默认槽在共享 Runtime 内，
宿主和插件须链接同一个动态库。各自静态链接的副本没有进程级唯一性。
绑定入口拥有动态频道名且弱引用原路由。替换默认路由不关闭原路由。最长点分段前缀优先，
例如 render 不匹配 renderer。相同前缀以后声明者为准。级别从 trace 到 fatal，
日志只用于诊断，业务失败需单独返回。两类入口都支持 write_text、延迟 write 和
`format(message, formatter, args...)`。format 延迟调用格式化器，实参仍按 C++ 规则求值。

频道、类别、来源和正文独立。上下文的两个数由调用者显式传递，零表示缺省。
错误分类只留下名称和值。序号按同步入口分配，并发生产时与缓冲接纳顺序可能不同。
本次增加了记录字段和计数状态，跨模块使用 logger、log_record 和 log_buffer 的双方须一起重编译。

## 缓冲与关闭

`caors/diagnostics/log_buffer.h` 从指定 PMR 预分配固定槽。每槽预算覆盖所有文本。
竞争、满载、字段超预算、非法 UTF-8、关闭和水位耗尽可用 `dropped(log_drop)` 分开查询。
默认超预算整条丢弃。truncate_utf8 模式验证正文，空间不足时保留完整码点前缀，
元数据保持完整。用记录的 truncated 和缓冲的 truncated() 查询截断。计数饱和。

单消费者 drain 只处理入口批次。外部回调在锁外执行，回调返回前队首仍占槽。
接收端抛出异常时计入 failures 并继续。flush 返回接纳水位，flushed 检查该水位及以前的
回调是否都已结束，包括失败项。物理持久化由接收端负责。

关闭时先替换或解除默认绑定，再调用旧路由 close。返回 false 表示仍有在途发射，
宿主在后续帧重复轮询。所有生产者静止后，缓冲 close 返回最终水位并拒绝新写入。
继续 drain 至 flushed 返回真。Web 不等待其他线程推进。
卸载插件前还须释放插件持有的入口、相关强弱引用、格式化器和接收端，并等待插件调用退出。
见[并发与预算测试](../../tests/diagnostics/logger/logger_test.cpp)和[共享库验证](../../tests/platform/callback_lifetime/host.cpp)。

## 把分配事件写入日志

游戏可链接 `caors::memory_diagnostics`，包含 `caors/integration/memory_diagnostics.h`，只观察使用指定调试资源的分配。

```cpp
caors::log_buffer buffer{256, 64 * 1024};
caors::logger log;
log.set_sink(&buffer, caors::log_level::debug);
caors::debug_tracking_resource assets;
caors::integration::set_memory_logger(assets, &log);
// 将 assets 交给加载器。等所有使用它的线程退出分配和释放操作后注销。
caors::integration::set_memory_logger(assets, nullptr);
```

一次成功的 32 字节、16 字节对齐分配会写入 `memory` 类别的 `allocate bytes=32 alignment=16`，归还时写入 `deallocate bytes=32 alignment=16`。低于日志阈值时跳过格式化。给日志缓冲选择独立于被观察资源的存储；宿主可分别查询资源的 `dropped_events()` 和缓冲的 `dropped()`，区分观察器递归抑制与日志写入丢弃。[安装消费用例](../../tests/installed_package/components/memory_diagnostics.cpp)

## 追踪任务和游戏作用域

宿主链接 `caors::execution_diagnostics`，包含 `caors/integration/execution_diagnostics.h`。下面的 `sink` 是宿主实现的 `caors::trace_sink`。只给手动执行器安装观察器，就能看到这条队列实际运行的每个工作项。游戏还可在任务内部标记更细的区间。

```cpp
using namespace caors;
integration::execution_trace observer{sink, "game-thread"};
caors::manual_executor main{4};
main.set_work_observer(&observer);
auto accepted = main.try_post(caors::work_item{[&]() noexcept {
  caors::scoped_zone zone{&sink, "update"};
  update_game();
}});
main.close();
main.poll();
main.set_work_observer(nullptr);
```

这次投递成功时，接收端的 `write(const trace_event&)` 先收到 `update`，再收到包含它的 `game-thread`。每条记录都带名称、单调时钟的起止时间和执行线程 ID。计时从开始调用工作项到调用返回，排队等待和随后销毁捕获对象的时间均排除。被拒绝的工作没有记录，关闭后兑现的预留续体照常记录。

手动执行器、串行执行器和线程池均支持 `set_work_observer`，默认关闭；关闭时跳过任务计时。宿主在静止期安装或注销，销毁观察器前须排空在途工作。名称和接收端须活过观察器或作用域。线程池可从多个 worker 同时调用同一个接收端；回调在队列锁外同步执行，耗时会推迟该线程处理后续工作。同线程重入同一接收端会丢弃记录，启用异常时会隔离接收端异常，分别用 `reentrant()`、`failures()` 查看饱和计数。

单独使用 `scoped_zone` 可链接 `caors::diagnostics` 并包含 `caors/diagnostics/trace.h`。区间必须在同一线程创建和结束，支持提前返回和异常展开；不要让它跨越可能换线程的协程挂起点。

## 有界捕获与逻辑区间

`caors/diagnostics/trace_buffer.h` 的 trace_buffer 按条数预分配。
start 返回本次捕获的身份，活动期间再次启动返回空。用 begin_span 取得跨线程结束凭据，
在任务结束时调用 end_span。instant 只记录一个时间点。trace_context 提供显式的
trace、span、parent 和可选 correlation，跨异步边界由宿主传递，不从日志或 TLS 推断。

生产者尝试加锁，争用、满载、名称超过 96 字节或凭据失效时计入 dropped。
同一 Runtime 中不同捕获的凭据不能混用。stop 封存当前批，未完成区间的结束时间取封存时刻，
incomplete 为真。普通同步区间按结束时间归属当前捕获，早于捕获起点已结束的区间丢弃，
跨起点的区间裁剪并标记不完整。逻辑区间使用显式身份，跨代结束直接拒绝。

snapshot 复制到调用方的 span，返回所需条数。输出不足时只复制前缀。
下一次 start 清空内部记录，已复制的名称独立存活。缓冲须活过所有调用，宿主在停止生产后析构。
协程挂起时不要保留 scoped_zone。通过工作项观察器记录每次执行，把跨挂起耗时放入逻辑区间。
见[切换执行器和捕获边界测试](../../tests/diagnostics/trace/trace_test.cpp)。

## 内存观测

`integration::set_memory_trace` 在静止期替换调试资源的单个观察器，显式选择
瞬时事件或分配日志。分配大小和对齐写入自有事件名，不改变资源统计。
默认不安装观察器。用 gauge 采样 bytes_in_use，用 peak 观察 peak_bytes_in_use。
每个采样字段独立，资源只统计经过自身的请求。

`integration::capture_leaks` 在调试资源锁内复制到预先准备的独立数组。
结果保留地址数值、大小、对齐、源码位置和文本副本。标签最多 95 字节，
文件及函数名各 255 字节，超出部分按字节截断。total 是存活项总数，
written 是已写条数，truncated 是已写记录中发生截断的条数。
complete 为假时应报告缺口。采集期间原始文本仍须可读，结果不再借用插件内存。

## 累计事件次数

包含 `caors/diagnostics/counter.h` 即可在任务生产端累计丢弃次数，编辑器按需读取。每个计数器初值为零，可由多个工作线程并发累加；宿主决定计数覆盖的生命周期。

```cpp
caors::counter dropped_jobs;
// 每次提交被拒绝时调用；批量丢弃可用 add(count)。
dropped_jobs.add();
const auto drops = dropped_jobs.snapshot();
```

`drops.value` 是 64 位无符号数。恰好达到最大值时仍是精确计数；再加一个正数后，读数保持最大值，`drops.overflowed` 持续为真。一次快照只对应这一个计数器。
