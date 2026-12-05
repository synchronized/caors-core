<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# M06 手动执行器首次验收

2026-12-05，以 `feature/foundation-redesign` 的 `0fce017c` 为起点，在 Windows x64 的 `windows-msvc-debug` 共享库配置验证 P08 的手动驱动部分。[当前接口](../reference/tasks.md#execution-手动执行器) · [专项用例](../../tests/execution/manual_executor/manual_executor_test.cpp)

- 容量为 1 时，失败投递保留同一只移动任务；腾出席位后重试一次，仅在下一轮执行。
- 普通队列满且关闭后，预留续体仍能进入同一 FIFO。未兑现的许可、已接纳但仍在移动的任务、执行中的回调都使状态维持在排空中。
- 两个手动执行器分别关闭后，源端已接纳的任务仍能向目标兑现许可；外部生产者也可放弃最后一个许可。

MSVC 19.41 Debug 构建并运行公开头、手动执行器、Core 擦除存储和旧 Tasks 的 executor、execution_context 五组测试，5/5 通过。新专项另连续运行 50 次，通过全部轮次。在全新前缀安装同一共享库后，clang-cl 23.1.6 独立消费公开头与导入库，成功在关闭后投递预留回调并排空。

```powershell
ctest --test-dir build/windows-msvc-debug --output-on-failure --no-tests=error --timeout 30 -R '^caors\.(headers|execution\.manual_executor|core\.foundation_storage|tasks\.(executor|execution_context))$'
ctest --test-dir build/windows-msvc-debug --output-on-failure --no-tests=error --timeout 30 --repeat until-fail:50 -R '^caors\.execution\.manual_executor$'
```

本次覆盖手动驱动与外部生产者。线程池 worker 的关闭与 join 随该后端接入复验；Web 单线程及其他版本平台仍由后续阶段验收。
