<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-001 自动驱动行为基线

以 `feature/jobs-foundation` 的 `809161a5` 为起点，按 [JOB-000 测试清单](2026-12-09-jobs-source-audit.md#job-001-测试清单)验收 v0.10.0 已有的 Jobs 自动驱动器。本批仅改测试和文档，公共 API、ABI 和运行库与起点相同。

## 可重复验证的行为

| 场景 | 观察与断言 |
| --- | --- |
| 构图与空图 | 空回调在 build 时返回 invalid。空图在普通和续体容量都为零时成功提交，立即到达 succeeded，晚登记同步通知，同图可以再次提交。关闭后拒绝新图。原套件覆盖自环、重复边和有向环。 |
| 接纳失败与许可回收 | 普通队列满仍可兑现续体。续体满或扩容 OOM 时未执行任何节点，队列无投递。同一张两批次图可以重试。适配器在第二次真实预留成功、返回许可前关闭 Scheduler，submit 返回 closed；新的 Scheduler 随后能用同一队列的两个席位跑完整张图。 |
| Busy、重提与旧投递 | 完成回调内重提同图副本，消费旧队列项后，新 Run 的节点尚未运行，第三次提交仍返回 busy。两个原生线程通过不同 Scheduler 向独立队列提交同图，并在两次提交都返回后才开始执行；只有一方接纳，另一方返回 busy 且席位可再次取得。对应 CJ128、CJ131。 |
| 终态、通知与排空 | 一次早登记交付停在 latch 时，另一线程能读终态并同步收到晚通知，Scheduler 仍未排空。两个早登记和一个晚登记回调各收到一次交付。持有外部许可时，Scheduler 可先排空，Executor 在释放许可后才 stopped。对应 CJ129、CJ133。 |
| 依赖、取消、Scratch 与预算 | 原套件覆盖失败分支跳过共用后继、独立分支完成、在途失败优先于取消、跨 worker 写入可见、Scratch 析构与对齐、按节点计数的协助预算，以及 await_job 在原执行器恢复。补强了节点内 wait/help_until 的 forbidden 断言。对应 CJ01–13、CJ134–135 中已有入口。 |

新增用例在 [baseline_test.cpp](../../tests/jobs/scheduler/baseline_test.cpp)，已有用例与本批补强在 [scheduler_test.cpp](../../tests/jobs/scheduler/scheduler_test.cpp)。原生测试由 [tests/CMakeLists.txt](../../tests/CMakeLists.txt)注册，单线程 Web 在[协议测试目标](../../tests/web/CMakeLists.txt)中编译同一份源码。跨线程同步只在原生配置编译，两个套件都由 CTest 限时。

## JOB-002 需要保留的证据

- 两个平台都观察到，释放 Graph 外部副本并排空后，只持有终态 Run 就能让 Callable 捕获继续存活。释放历史句柄后弱引用过期。当前 `run_state::graph` 保留强引用；CJ130 要求分离观察状态与执行存储。测试只断言最终释放，并打印中间状态，允许将来提前回收。[调度器实现](../../src/caors/jobs/scheduler.cpp)
- 对可内联的小回调，两端都观察到一次 `on_complete` 登记期间有两次移出对象的析构。计数覆盖整个登记调用；锁的范围由实现确认：回调入列在 Scheduler 锁内，内联目标搬迁可在移动后销毁原对象。最终持有捕获的回调在交付后析构时可重入查询状态。JOB-002 应处理登记路径上的锁内搬迁。本轮未对移出对象的析构发起自锁探测。[登记入口](../../src/caors/jobs/scheduler.cpp) · [内联搬迁](../../include/caors/core/erased_storage.h) · [类型操作](../../include/caors/core/storage_ops.h)
- 资源故障注入覆盖实际 Executor 许可扩容。Jobs 内部标准容器和 `make_shared` 的 OOM 保证尚待单独验证。现有 Jobs 入口拒绝节点内直接 pump/wait/help_until；节点主动轮询另一底层 Executor 的行为仍由旧 Scratch 用例覆盖。后续驱动需明确该间接路径的边界。

## 本地复验

| 配置 | 执行结果 |
| --- | --- |
| Windows x64，MSVC 19.41，VS 2022 共享 Debug | Jobs、Manual/Serial Executor、Thread Pool、Async Runtime 的 CTest 5/5。完整 Jobs 套件再连续重复 25/25。单跑新增过滤器 `[jobs.baseline]`，8 个用例、89 个断言通过。 |
| Web wasm32，Emscripten 5.0.6，静态 Release，Node | CTest 11/11，含完整 Web 协议套件。单跑同一过滤器，6 个用例、70 个断言通过。 |

以下命令在本机已有构建目录执行，Web 命令运行前加载 emsdk 环境。各构建和测试退出码均为 0；本机原始日志在 `build/jobs-preflight/job-001/`。

```powershell
cmake --build build/job-000-vs --config Debug --target caors_jobs_scheduler_test --parallel 4
ctest --test-dir build/job-000-vs -C Debug -R 'caors\.(jobs\.scheduler|execution\.(thread_pool|manual_executor|serial_executor)|async\.runtime)$' --timeout 90 --no-tests=error --output-on-failure
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.jobs\.scheduler$' --repeat until-fail:25 --timeout 90 --no-tests=error --output-on-failure
cmake --build build/jobs-preflight/web --target caors_web_protocol_test --parallel 3
ctest --test-dir build/jobs-preflight/web --timeout 90 --no-tests=error --output-on-failure
```

**可以进入 JOB-002。** 此批覆盖现有自动驱动的基线。Linux 六组留在 JOB-007；此前的 Windows/Web 全量矩阵见[前置验收](2026-12-09-jobs-baseline-preflight.md)。新驱动及 Benchmark 按各自任务验收。
