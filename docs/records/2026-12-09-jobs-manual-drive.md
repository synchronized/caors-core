<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-003 手动调度接纳与推进

基于 `feature/jobs-foundation` 的 `2e292a9c`，在 [JOB-002 共用节点核心](2026-12-09-jobs-execution-core.md)上增加显式的 `scheduler(manual_drive_t)` 构造。游戏侧可以持有 `scheduler jobs{manual_drive}`，按帧调用 `pump(n)`。新构造属于现有 `caors::jobs` 组件；原构造、公开对象布局与组件依赖保持兼容。使用新构造的动态库消费端需要链接含该符号的版本。[公开接口](../../include/caors/jobs/scheduler.h) · [使用说明](../reference/jobs.md#驱动与关闭)

## 实现与边界

- 手动 Scheduler 没有 Executor 目标。只有自动模式的 Run 才构造拓扑批次、成员索引和许可数组，并在接纳前逐批预留续体。两种模式都需要为节点依赖、就绪状态和在途计数准备执行工作区。构图时的静态拓扑仍由图持有。对应 CJ03、CJ04、CJ08、CJ15、CJ16。
- 两种模式在同一个 `submit` 入口检查关闭与 Busy，在持锁发布 Run 时重新检查关闭并取得 Graph 共享执行权。手动模式提交非空图后保持 pending，`pump` 直接认领节点；原生外部线程调用 `help_until` 时也可协助推进。空图在提交期间进入终态。节点失败、取消、完成交付和排空复用现有实现。对应 CJ02、CJ07、CJ09、CJ12、CJ128–131、CJ134。[调度器实现](../../src/caors/jobs/scheduler.cpp)
- 故障覆盖包括自动侧续体席位耗尽、两种模式互相返回 Busy、节点显式失败及在途取消。Jobs 标准分配失败的完整故障注入仍待专项验证。本任务未测性能，暂无按节点成本或帧延迟结论。

## 回归场景

同一份[手动驱动测试](../../tests/jobs/scheduler/manual_drive_test.cpp)接入原生 Jobs 套件与 Web 协议套件。

| 场景 | 实测行为 |
| --- | --- |
| 两张依赖图与预算 | 提交后零节点执行；零预算不推进。两次单节点预算轮换两张图。关闭后拒绝新提交，较大的预算只返回实际剩余节点数。 |
| 跨模式复用与许可 | 耗尽自动执行器的续体席位时手动提交仍成功。手动 Run 和自动 Run 分别持有执行权时，另一模式均收到 busy；终态后同图可重提。 |
| 空图、失败与完成 | 空图立即成功。失败后继不计入预算，独立分支仍执行。节点内嵌套 pump 返回零。完成回调内可观察终态，交付期间尚未排空。 |
| Async 观察 | 轮询等待方的 Executor 不会推进手动图；手动图完成后，还需轮询等待方自己的 Executor 才恢复协程。Web 的 wait/help_until 仍返回 forbidden。 |
| 原生在途取消 | 用 latch 固定节点已进入的时点，再关闭并取消。节点退出前 Run 未就绪；在途节点记录失败后最终为 failed，未启动的后继跳过。 |

## 本机复验

Windows 使用 VS 2022 x64、14.41 工具集；clang-cl 使用 LLVM 19.1.7。Web 使用 Emscripten 5.0.6、单线程 wasm32 和 Node。以下命令针对已有构建目录；Web 终端先加载 emsdk 环境。本机日志位于 `build/jobs-preflight/job-003/`。

```powershell
cmake --build build/job-000-vs --config Debug --target caors_jobs_scheduler_test --parallel 3
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.(jobs\.scheduler|execution\.(manual_executor|serial_executor|thread_pool)|async\.runtime)$' --timeout 90 --no-tests=error --output-on-failure
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.jobs\.scheduler$' --repeat until-fail:50 --timeout 90 --no-tests=error --output-on-failure

cmake --build build/jobs-preflight/windows-clang-cl-static-release --target caors_jobs_scheduler_test --parallel 3
ctest --test-dir build/jobs-preflight/windows-clang-cl-static-release -C Release -R '^caors\.jobs\.scheduler$' --timeout 90 --no-tests=error --output-on-failure

cmake --build build/jobs-preflight/web --parallel 3
ctest --test-dir build/jobs-preflight/web --timeout 90 --no-tests=error --output-on-failure
```

| 配置 | 结果 |
| --- | --- |
| Windows MSVC 共享 Debug | 相关 CTest 5/5，完整 Jobs 套件另连续通过 50/50 次。单跑 `[jobs.manual]`，5 个用例、76 个断言通过。 |
| Windows clang-cl 静态 Release | 完整 Jobs 套件 1/1 通过。 |
| Web 静态 Release | 全部默认目标构建成功，CTest 11/11。单跑 `[jobs.manual]`，4 个用例、66 个断言通过。 |

**可以进入 JOB-004。** Linux 六组按本轮范围留在 JOB-007；当前验收覆盖手动接纳和公共 pump，独占 Inline 入口由 JOB-004 单独验证。
