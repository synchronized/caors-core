<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# M06 定时器验收

以 `feature/foundation-redesign` 的 `9967a8fa` 为基线，验证 [Execution 定时器](../reference/tasks.md#execution-定时器) 的原生与单线程 Web 路径。

| 本机环境 | 验证结果 |
| --- | --- |
| Windows x64，MSVC Debug 共享库 | 5 组 Execution 专项和公开头测试全部通过。定时器专项连续运行 100 轮，每轮包含 128 次已到期任务的取消尝试，逐项比较取消结果与最终回调次数。 |
| Emscripten 单线程 Debug，Node | Web 协议测试通过。对已关闭的手动执行器按预算投递，分别轮询定时服务与目标执行器，验证截止顺序、同一截止时间的投递顺序、未来任务取消及许可归还。 |

[原生用例](../../tests/execution/timer_service/timer_service_test.cpp)还覆盖插入更早的截止时间、容量为一的回调再次定时、跨服务及过期句柄、目标席位不足，以及预留许可时重入关闭后的回滚。[Web 用例](../../tests/web/platform_test.cpp)使用已经到期或远期的截止时间，直接由宿主推进。

```powershell
ctest --test-dir build/windows-msvc-debug --output-on-failure --timeout 30 --no-tests=error -R '^caors\.(headers|execution\.)'
ctest --test-dir build/windows-msvc-debug --output-on-failure --timeout 30 --no-tests=error --repeat until-fail:100 -R '^caors\.execution\.timer_service$'
ctest --test-dir build/p08-execution-web --output-on-failure --timeout 30 --no-tests=error -R '^caors\.web\.protocol$'
```

原生测试检查回调时刻不早于截止时间。调度延迟和高负载下取消的成本未作性能测量；原生 Linux 与并发 sanitizer 留待平台专项验收。
