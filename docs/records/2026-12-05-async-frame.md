<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P09 协程帧寿命与父任务恢复

基于 `feature/foundation-redesign` 的 `78a5796a` 实施 M07 测试原型。测试用显式 operation 持有根帧，父帧中的等待对象持有子帧。子任务第一次切换执行器前，先取得目标的投递许可和返回父执行器的许可；任一预留失败就留在原执行器。两端共享同一个 CAORS 执行库。[探针](../../tests/async/frame/task_probe.h) · [测试](../../tests/async/frame/frame_test.cpp)

| 本机环境 | 验证范围 |
| --- | --- |
| Windows x64 MSVC Debug 共享库 | 宿主启动、独立 DLL 创建子帧。分别推进两个手动执行器，确认关闭接纳后仍可投递返回、恢复父任务并且各帧参数只析构一次。另在两个真实线程池间反复切换。 |
| Emscripten 单线程 Debug，Node | 共用手动执行器测试及 4,096 层嵌套等待。首次用无界直接转移触发栈溢出。将同一次投递内的连续对称转移限制为每段 32 次，退回循环再接下一段，两端均通过原深度测试，队列只消费一个工作项。32 是探针取值。 |

两端还覆盖未启动帧放弃、起始投递被拒后的重试，以及返回许可或目标许可不足。复现命令如下。

```powershell
ctest --test-dir build/windows-msvc-debug -R '^caors\.async\.frame$' --timeout 30 --no-tests=error --output-on-failure
ctest --test-dir build/p08-execution-web -R '^caors\.async\.frame$' --timeout 30 --no-tests=error --output-on-failure
```

原型限于无结果、无异常的任务和存活的模块。正式 runtime/scope、带类型的结果、异常与取消、外部 producer 和运行中卸载未在此验证。旧 Tasks 的迁移条件见[实施计划](../plans/foundation-redesign.md#旧-tasks-的退役顺序)。
