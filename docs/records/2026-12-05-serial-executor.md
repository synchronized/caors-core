<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# M06 串行执行器验收

在 `feature/foundation-redesign` 的 `35536211` 基础上，验证串行执行器借用手动执行器、线程池和另一层串行执行器的行为。[接口与用法](../reference/tasks.md#execution-串行执行器) · [专项用例](../../tests/execution/serial_executor/serial_executor_test.cpp)

| 环境 | 结果 |
| --- | --- |
| Windows x64 MSVC Debug 共享库 | 公开头、手动执行器、线程池、串行执行器 4 组 CTest 通过。串行专项 7 个用例、68 条断言，另连续运行 100 轮。 |
| Windows x64 clang-cl 23.1.6 | 在新前缀安装 MSVC 共享库，独立调用方通过公开头及导入库创建串行执行器。线程池与串行执行器同时关闭后，预留回调在先前的普通回调之后执行，最终排空。 |
| Emscripten 单线程 Debug，Node | `caors.web.protocol` 通过。一次 `poll_n(1)` 仅执行普通任务，下一轮兑现关闭前取得的串行许可。[Web 用例](../../tests/web/platform_test.cpp) |

专项主动将两个底层回调的调度顺序反转，并让底层在投递者返回前执行完任务，以验证发布顺序和席位寿命。四个生产者共投递 160 项任务，验证无重叠、各生产者顺序及容量不足后的重试。阻塞第一个串行回调时，另一个 worker 仍能完成无关任务。两层串行许可的预留失败、放弃和关闭后兑现均已覆盖。

```powershell
ctest --test-dir build/windows-msvc-debug --output-on-failure --timeout 30 --no-tests=error -R '^caors\.(headers|execution\.(serial_executor|manual_executor|thread_pool))$'
ctest --test-dir build/windows-msvc-debug --output-on-failure --timeout 30 --no-tests=error --repeat until-fail:100 -R '^caors\.execution\.serial_executor$'
ctest --test-dir build/p08-execution-web --output-on-failure --no-tests=error -R '^caors\.web\.protocol$'
```

上述结果限于本机 Windows 与 Node 单线程 Web；原生 Linux 和并发 sanitizer 属于版本验收范围。
