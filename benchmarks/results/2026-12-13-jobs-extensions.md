<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Jobs 扩展集中测量

功能提交 `8d362c8e8318a5bea0bb2185466425e072b4b565`。主机为 Windows x64、Intel Core i5-8600K。原生为 MSVC 19.41 x64 静态 Release，Web 为 Emscripten 5.0.6 单线程 wasm32 静态 Release，在同一台主机用 Node 运行。两端顺序各测三轮。命令见[基准指南](../../docs/engineering/benchmarking.md)，每轮分位数见 [CSV](2026-12-13-jobs-extensions.csv)。

| 负载 | 原生 P50（ns） | Web P50（ns） |
|---|---:|---:|
| `binding_rebuild` | 3,800 | 7,400 |
| `binding_reuse` | 1,800 | 5,400 |
| `binding_owned_inline` | 1,900 | 7,500 |
| `static_blocks` | 7,800 | 10,400 |
| `joined_blocks` | 9,100 | 12,200 |
| `once_chain` | 17,300 | 25,950 |
| `persistent_chain` | 10,400 | 16,100 |

上表取三轮 P50 的中位数。每轮 32 次预热、256 个计时样本，另行运行分配计数。分块的 grain 1、8、32、128 均有记录。绑定对照共处理 256 项，长链包含 64 个节点。

| 平台及 worker 数 | 默认队列 P95 / P99（ns） | Lane 队列 P95 / P99（ns） | 工作项/秒 | 回调时间占 worker 可用时间 |
|---|---:|---:|---:|---:|
| windows × 1 | 306,300 / 306,500 | 272,400 / 282,300 | 742,459 | 81.3% |
| windows × 2 | 927,100 / 927,600 | 1,050,000 / 1,061,500 | 217,152 | 12.0% |
| web × 1 | 355,900 / 356,200 | 300,000 / 303,900 | 520,855 | 27.1% |

每轮提交 256 个混合作业。并发度为 1 的项使用手动执行器，原生双 worker 使用线程池。利用率只计用户回调耗时，时间窗口包括入队与排空。结果依赖主机、编译器及负载。
