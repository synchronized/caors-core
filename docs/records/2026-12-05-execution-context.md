<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# M06 执行上下文验收

在 `feature/foundation-redesign` 的 `8b1e3008` 基础上验证 EV04。Windows x64 MSVC Debug 的测试程序和独立测试 DLL 均链接同一个 CAORS 共享库。[查询契约](../reference/tasks.md#execution-执行上下文) · [宿主用例](../../tests/execution/current/host.cpp) · [模块探针](../../tests/execution/current/peer.cpp)

宿主和 DLL 各自通过当前执行器预留续体，用三个执行器不同的接纳结果区分实际目标。串行任务嵌套轮询手动执行器再返回时，两端均能观察到执行器切换，worker 的池与编号在各层一致。另用两个同时运行的 worker 和一个外部轮询线程验证线程隔离，并在工作项析构中检查上下文仍然有效。

| 本机环境 | 结果 |
| --- | --- |
| Windows x64 MSVC Debug 共享库 | 执行上下文、手动执行器、线程池、串行执行器与公开头共 5 组通过。执行上下文专项重复 50 轮通过。 |
| Emscripten 单线程 Debug，Node | Web 协议测试通过。串行回调内可查询执行器，worker 为空，退出轮询后执行器恢复为空。 |

```powershell
ctest --test-dir build/windows-msvc-debug -R '^caors\.(headers|execution\.(current|manual_executor|serial_executor|thread_pool))$' --timeout 30 --no-tests=error --output-on-failure
ctest --test-dir build/windows-msvc-debug -R '^caors\.execution\.current$' --repeat until-fail:50 --timeout 30 --no-tests=error --output-on-failure
ctest --test-dir build/p08-execution-web -R '^caors\.web\.protocol$' --no-tests=error --output-on-failure
```

跨模块实测范围为 Windows 共享库。原生 Linux 共享库与并发 sanitizer 留待版本平台验证。
