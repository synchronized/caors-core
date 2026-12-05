<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# M07 Async 与 Jobs 本机验收

2026-12-05 在 `feature/foundation-redesign` 验证 CAORS 仓内的 P10、P11 和跨模块组合。实现提交为 `c5b961c4`；`a70a7187` 使内置 Catch 测试入口与被测目标使用一致的 ASan 配置。Execution 的许可、定时器与执行器契约沿用 M06。[目标契约](../plans/foundation/execution-async-jobs.md) · [P09 帧寿命验收](2026-12-05-async-frame.md)

| 环境 | 实际覆盖 |
| --- | --- |
| Windows x64 MSVC Debug，共享库 | 全量 86/86。Async 运行时与 Jobs 调度器两个 CTest 各连续通过 50 轮。 |
| Windows x64 Clang AddressSanitizer，静态库，RelWithDebInfo | Async 运行时与 Jobs 调度器两个 CTest 各连续通过 12 轮。 |
| Windows 安装包 | 新前缀和迁移后的前缀各 5/5。独立 consumer 使用安装头文件构图、提交作业，并从协程读取最终状态。 |
| Emscripten 单线程，Node | Web 协议与协程帧测试各通过 8 轮。禁用异常时，Async 公共接口探针与 Jobs 实现通过语法编译。 |

## 核心场景

- Async 覆盖多输入同时完成、首项取消、组合撤回、跨运行时和续体不足时回收登记、保留原句柄并重试。关闭与新根任务并发时，成功接纳的任务能排空，拒绝的任务不会执行。[组合测试](../../tests/async/runtime/when_test.cpp) · [运行时测试](../../tests/async/runtime/runtime_test.cpp)
- Jobs 用两个原生 worker 各写入一项，再由共同后继读取并合并。用例还检查拒绝非法图、重复运行、提交容量不足、关闭后继续运行、在途取消、显式失败、回调次数、预算与跨图轮换，以及固定分块的归约次序。[调度和算法测试](../../tests/jobs/scheduler/scheduler_test.cpp)
- 组合层用真实的完成回调把图的终态送回等待协程的执行器。撤回观察者后，外部生产者持有运行时席位，直到图实际完成。单线程 Web 的等待使用有限轮询，阻塞接口返回错误。[组合层](../../include/caors/integration/await_job.h) · [安装包 consumer](../../tests/installed_package/consumer/coroutine.cpp)

## 复现与范围

```powershell
ctest --test-dir build/windows-msvc-debug -j 3 --timeout 90 --output-on-failure
ctest --test-dir build/windows-msvc-debug -R '^caors\.(jobs.scheduler|async.runtime)$' --repeat until-fail:50 --timeout 35 --no-tests=error --output-on-failure
ctest --test-dir build/m07-async-jobs-asan -R '^caors\.(jobs.scheduler|async.runtime)$' --repeat until-fail:12 --timeout 35 --no-tests=error --output-on-failure
ctest --test-dir build/p08-execution-web -R '^caors\.(async.frame|web.protocol)$' --repeat until-fail:8 --timeout 40 --no-tests=error --output-on-failure
```

Clang ASan 使用与编译器匹配的 LLVM 运行库。Debug CRT 在进入 `main` 前报告非法释放，仅包含 `<iostream>` 且未链接 CAORS 的最小程序也能复现。本次 ASan 结果来自使用发行版 CRT 的 RelWithDebInfo 配置。

本机未启用 WSL，Linux 原生矩阵留到 M08。M09 负责真实 Gneiss 工作负载和关闭顺序。跨平台发布验收及性能阈值不计入本次本机结论。首版按计划使用静态拓扑与有限执行轮次；后续若真实负载显示调度开销成为瓶颈，再用相同图与分块比较调度策略。

## M08 复验：P12 浏览器单线程

在 Windows 上通过 Playwright 分别启动 Chrome 158.0.8127.37 和 Edge 158.0.4370.45，同一份 WebAssembly 产物各连续通过三次。复现时构建 `caors_web_browser_smoke`，将 `CHROME_PATH` 设为浏览器路径，再运行 `node tests/web/browser_test.cjs build/p08-execution-web/tests/web`。[浏览器用例](../../tests/web/browser_smoke.cpp)

协程在游戏执行器上挂起后，宿主关闭运行时、调度器和两个执行器的接纳。浏览器随后分两轮分别运行前驱和后继，值依次变为 21 和 42，下一轮才回到游戏执行器取得成功终态。宿主销毁前检查运行时与调度器已排空、两个执行器已停止；销毁后的下一轮检查执行器队列跟踪资源的分配与释放次数相等，在用字节为零。这项分配检查只覆盖传入队列的资源。真实 Gneiss 世界销毁仍归 M09。
