<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Diagnostics 日志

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
