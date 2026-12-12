<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-002 节点执行核心

起点为 `feature/jobs-foundation` 的 `458bf6bb`。本批统一 v0.10.0 自动投递和宿主 `scheduler::pump` 的节点执行，保留公共头、构造签名和组件依赖。手动 Scheduler 的接纳留给 JOB-003。[版本计划](../versions/v0.11.0.md)

## 执行与所有权

- 两个入口都在调度锁内调用 `run_state::claim`。自动投递优先从自己的拓扑批次取节点，宿主继续在活动 Run 间轮换。认领增加在途计数；`execute` 在锁外运行 Callable，并结束节点的 Scratch 作用域。随后在锁内通过 `resolve` 传播依赖或失败，尝试发布终态。末节点、首次取消及空图接纳使用同一个终态入口。[调度器实现](../../src/caors/jobs/scheduler.cpp)
- `finish_if_ready` 在所有在途节点退出后，持锁移出工作区和观察者，释放 Graph Busy，并发布终态。解锁后归还许可、释放图引用并交付通知。旧投递只持有 Run 和批次的两个下标；下次认领先检查工作区是否仍存在。旧投递收尾仍计入 Scheduler 排空。对应 CJ128–131、CJ134–135。
- `on_complete` 在锁外构造拥有回调的节点，重新持锁核对状态。仍在执行时按登记顺序链接节点；这时若已到达终态，就在登记线程直接交付。最终捕获及移动后源对象的析构都在锁外。变更后的调用方语义见 [Jobs 参考](../reference/jobs.md#驱动与关闭)。

每次 Run 单独分配可回收的工作区，每个早登记的完成回调单独分配节点。已观察到终态的晚登记走直接调用路径。相较旧版回调向量的分配和延迟开销留到 JOB-008 测量。Jobs 内部标准分配失败的完整故障注入仍是后续验证项。

## 回归与复验

以真实队列保留旧投递，让宿主先执行最后一个节点，或在认领前取消。两条路径都在保留历史句柄时释放最后一个图捕获，其析构函数能重入查询终态。小回调的移出对象也在登记期间重入查询。原生并发用例从两个线程登记共 32 个观察者，第三个线程取消，逐个检查每个观察者恰好收到一次取消终态。[回归用例](../../tests/jobs/scheduler/baseline_test.cpp)

本机日志统一保存在 `build/jobs-preflight/job-002/`。Windows 使用 x64 VS 2022、14.41 工具集；Web 使用 Emscripten 5.0.6、单线程 wasm32 和 Node。以下 Windows 命令针对本机已有目录，clang-cl 使用配置时固定的 LLVM 19.1.7。在加载 emsdk 环境后执行 Web 命令。

```powershell
cmake --build build/job-000-vs --config Debug --target caors_jobs_scheduler_test --parallel 3
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.(jobs\.scheduler|execution\.(thread_pool|manual_executor|serial_executor)|async\.runtime)$' --timeout 90 --no-tests=error --output-on-failure
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.jobs\.scheduler$' --repeat until-fail:100 --timeout 90 --no-tests=error --output-on-failure

cmake --build build/jobs-preflight/windows-clang-cl-static-release --target caors_jobs_scheduler_test --parallel 3
ctest --test-dir build/jobs-preflight/windows-clang-cl-static-release -C Release -R '^caors\.jobs\.scheduler$' --timeout 90 --no-tests=error --output-on-failure

cmake --build build/jobs-preflight/web --parallel 3
ctest --test-dir build/jobs-preflight/web --timeout 90 --no-tests=error --output-on-failure
```

| 本次验证 | 结果 |
| --- | --- |
| Windows MSVC 共享 Debug | Jobs、Execution 和 Async 相关 CTest 5/5。完整 Jobs 套件另连续通过 100/100 次，含两个登记线程与取消线程的竞争用例。 |
| Windows clang-cl 静态 Release | 完整 Jobs 套件 1/1。 |
| Web 静态 Release | 全部默认目标构建成功，CTest 11/11。 |
| 单跑 `[jobs.baseline]`，随机种子 140 | Windows 9 个用例、137 个断言；Web 6 个用例、81 个断言，全部通过。 |

**可进入 JOB-003。** 本批验证现有 Executor 驱动与宿主协助入口。Linux 六组依约留到 JOB-007，本批未运行 sanitizer 或 Benchmark。
