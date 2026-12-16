<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 作业与诊断联合测量

源码 `b586ffaaaf8d17671e12eceea422a5e9de2fed78`，Windows 10 x64 19045，
Intel Core i5-8600K，MSVC 19.41.34120，Ninja 静态 Release。使用自定义 build/perf
构建目录，未指定 preset。按[基准指南](../../docs/engineering/benchmarking.md)连续运行三轮。
测量期间同机存在并发编译，尾延迟包含主机争用。结果仅用于核验观察维度和负载覆盖，
不与空闲主机直接比较，也不据此调整默认调度策略。

每轮基础基准中共享复制和日志各 100000 次，叶节点操作及作业观测各 10000 次，
记录每次平均时间。驱动器每组预热 32 次、计时 256 次，记录单轮中位数。
五种图形取自动驱动复用图的总时间。扩展项斜杠后为传入的粒度参数，
new 为单独执行统计的调用线程分配次数，不代表进程总分配。

混合队列每轮提交 256 个工作项，默认队列与附加 Lane 各 128 项。
按队列分别对排队时间取最近秩分位数。吞吐按入队到排空总时长计算。
回调占比为回调时长之和除以总时长和 worker 数的乘积，手动推进按单线程计算，
线程池使用两个 worker。外部协助不计入 Lane 工作项。

| 项目 | 第一轮 | 第二轮 | 第三轮 | 中位数 |
|---|---:|---:|---:|---:|
| value.copy_shared (µs) | 0.015276 | 0.131053 | 0.015221 | 0.015276 |
| value.patch_leaf (µs) | 0.65596 | 2.1078 | 0.68325 | 0.68325 |
| value.diff_leaf (µs) | 0.37475 | 2.3345 | 0.34481 | 0.37475 |
| log.filtered (µs) | 0.035879 | 0.039655 | 0.037557 | 0.037557 |
| log.default_enqueue_drain (µs) | 1.40755 | 0.751269 | 0.868419 | 0.868419 |
| log.bound_enqueue_drain (µs) | 1.10953 | 0.20571 | 0.834441 | 0.834441 |
| jobs.profile.off (µs) | 1.04477 | 7.14427 | 1.30495 | 1.30495 |
| jobs.profile.execution (µs) | 1.16396 | 1.13628 | 1.32244 | 1.16396 |
| jobs.profile.waits (µs) | 10.7564 | 6.95156 | 8.57283 | 8.57283 |
| chain 自动复用 (µs) | 69.8 | 41.45 | 62 | 62 |
| wide 自动复用 (µs) | 24.8 | 26.3 | 29.55 | 26.3 |
| fork_join 自动复用 (µs) | 52.8 | 50.9 | 56 | 52.8 |
| irregular 自动复用 (µs) | 62.45 | 55.25 | 53.15 | 55.25 |
| mixed 自动复用 (µs) | 83.8 | 72.85 | 79.8 | 79.8 |
| binding_owned_inline / 32 (µs) | 1.9 | 1.8 | 2 | 1.9 |
| binding_owned_inline / 32 (new) | 8 | 8 | 8 | 8 |
| binding_rebuild / 32 (µs) | 4 | 4.1 | 4.1 | 4.1 |
| binding_rebuild / 32 (new) | 27 | 27 | 27 | 27 |
| binding_reuse / 32 (µs) | 1.9 | 1.8 | 1.9 | 1.9 |
| binding_reuse / 32 (new) | 7 | 7 | 7 | 7 |
| joined_blocks / 1 (µs) | 49.1 | 50.35 | 49.7 | 49.7 |
| joined_blocks / 1 (new) | 58 | 58 | 58 | 58 |
| joined_blocks / 128 (µs) | 2.9 | 3.1 | 3 | 3 |
| joined_blocks / 128 (new) | 25 | 25 | 25 | 25 |
| joined_blocks / 32 (µs) | 4.8 | 4.8 | 4.8 | 4.8 |
| joined_blocks / 32 (new) | 35 | 35 | 35 | 35 |
| joined_blocks / 8 (µs) | 10 | 10.3 | 10 | 10 |
| joined_blocks / 8 (new) | 45 | 45 | 45 | 45 |
| once_chain / 8 (µs) | 18.2 | 19.5 | 18.9 | 18.9 |
| once_chain / 8 (new) | 32 | 32 | 32 | 32 |
| persistent_chain / 8 (µs) | 11.3 | 11.6 | 11.5 | 11.5 |
| persistent_chain / 8 (new) | 5 | 5 | 5 | 5 |
| static_blocks / 1 (µs) | 77.3 | 80.5 | 77.5 | 77.5 |
| static_blocks / 1 (new) | 49 | 49 | 49 | 49 |
| static_blocks / 128 (µs) | 1.8 | 1.8 | 1.8 | 1.8 |
| static_blocks / 128 (new) | 16 | 16 | 16 | 16 |
| static_blocks / 32 (µs) | 3.6 | 3.4 | 3.4 | 3.4 |
| static_blocks / 32 (new) | 26 | 26 | 26 | 26 |
| static_blocks / 8 (µs) | 8.7 | 8.6 | 9 | 8.7 |
| static_blocks / 8 (new) | 36 | 36 | 36 | 36 |
| 手动 default_queue_delay P95 (µs) | 318.8 | 496 | 342.2 | 342.2 |
| 手动 default_queue_delay P99 (µs) | 319.1 | 496.5 | 342.4 | 342.4 |
| 手动 lane_queue_delay P95 (µs) | 280.4 | 388.2 | 305 | 305 |
| 手动 lane_queue_delay P99 (µs) | 291.2 | 398.7 | 315.7 | 315.7 |
| 手动 吞吐 (项/s) | 707965 | 468864 | 659794 | 659794 |
| 手动 回调占比 (%) | 79.5354 | 77.619 | 80.8247 | 79.5354 |
| 线程池 default_queue_delay P95 (µs) | 12962.1 | 5208.4 | 47958.4 | 12962.1 |
| 线程池 default_queue_delay P99 (µs) | 12962.9 | 5208.7 | 47958.6 | 12962.9 |
| 线程池 lane_queue_delay P95 (µs) | 13205.6 | 5429.4 | 48205.8 | 13205.6 |
| 线程池 lane_queue_delay P99 (µs) | 13216.3 | 5439.4 | 48216.2 | 13216.3 |
| 线程池 吞吐 (项/s) | 19193.4 | 20856.9 | 5295.33 | 19193.4 |
| 线程池 回调占比 (%) | 1.06876 | 1.18746 | 0.308308 | 1.06876 |
