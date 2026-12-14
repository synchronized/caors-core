<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 缓冲、预算与外部交付本地验收

2026-12-14 在 `feature/buffer-budget` 上，以 `59327aba` 为代码基线。
覆盖[实施计划](history/caors-implementation-v0264.md)的 CAORS-030、031、041、045、079、084–087。
范围为基础库现有消费者和模拟后端。接口契约见[字节预算](../reference/memory.md#字节预算)
及[结果观察](../reference/tasks.md#非抛出观察)。

## 证据

- [分配器传播](../../tests/memory/allocator/propagation_test.cpp)验证复制构造选默认资源，
  赋值保留目标资源，跨资源移动不接管原地址。Windows [DLL 边界](../../tests/memory/pmr_boundary/host.cpp)
  验证宿主释放生产端冻结的切片。生产端取过可写指针，冻结复制保留两个有效字节。
- [缓冲](../../tests/core/byte_buffer/byte_buffer_test.cpp)与[同步预算](../../tests/memory/budget/memory_budget_test.cpp)
  验证直接冻结与复制、容量峰值、失败回滚、超额快照与多预算回滚。
  [等待队列](../../tests/async/runtime/budget_test.cpp)在降额后释放最后一份共享切片，观察队首在恢复前已获得额度。
- [交付测试](../../tests/async/runtime/outcome_test.cpp)将异步取得的凭证移交给唯一观察者，
  验证关闭后使用原许可、重复报告被拒绝、撤回等待后写入器存活至实际完成及无人领取时释放。
  首次 MSVC 运行发现生产端未取得共享状态，改为分别构造两端后复测通过。
  [续体排空](../../tests/async/runtime/continuation_drain_test.cpp)继续覆盖队列满、关闭与回调交错。
- [无异常调用方](../../tests/no_exceptions/main.cpp)在编译时断言已禁用异常，执行资源传播、预算拒绝、
  临时资源冻结拒绝、观察撤回和生产端排空。MSVC 使用 `/EHs-c-`，编译器报告覆盖默认异常选项
  及标准库未启用展开语义的警告。Web 使用 `-fno-exceptions`。两端均链接常规配置的库。

## 执行

Windows 使用 VS 2022 x64 开发环境、MSVC 19.41、Debug 动态库。Web 使用已加载 EMSDK 的
Emscripten Release 构建和 Node 宿主。以下命令在对应环境的已配置构建目录上执行。

```powershell
cmake --build build/windows-msvc-debug -j 5
ctest --test-dir build/windows-msvc-debug --output-on-failure --timeout 90
cmake --build build/contracts-web -j 4
ctest --test-dir build/contracts-web --output-on-failure --timeout 90
```

Windows 全量通过 137/137。使用 `cmake/caors_verify_installed_package.cmake` 验证动态库安装包，
原安装位置和迁移位置的消费者分别通过 29/29。

Windows 另用 `[outcome],[budget]` 选择 14 个专项用例，按随机顺序分别以
11、23、57、89、139 为种子运行，五轮均通过。每轮包含两组各 64 次并发竞争。
Web 通过 13/13，覆盖手动执行器，不承担原生多线程竞争验证。

## 追加评审与回归

复核 `267cda15..0e45447b` 时，在 MSVC Debug 预备一个续体许可，并在任务接纳后
让运行时 PMR 资源拒绝分配。旧实现登记等待时扩容，无异常调用方遇到未处理的异常。
持续拒绝分配时，终态发布创建临时容器也会分配，导致进程终止。

将节点放入等待协程帧后，同一故障注入在启用和禁用异常的调用方均能完成。
[共享观察回归](../../tests/async/runtime/outcome_test.cpp)检查撤回中间项、尾项及重新追加后的顺序，
[无异常调用方](../../tests/no_exceptions/main.cpp)检查登记、撤回和发布期间运行时资源分配次数不增加。
此结论限于已接纳且预备续体席位的场景，创建协程、操作状态和执行器扩容仍可能分配。

复跑上述 Windows 全量 137/137、Web 13/13。Windows 另以种子 987 随机排序运行
`[outcome],[budget],[interleaving]`，16 个用例通过。安装与迁移结果沿用上节基线，未在此次修复后复跑。

## 边界

本次限于本地 Windows 和 Web。未运行 Linux、TSan 或整库关闭异常的构建，
现有无异常探针只验证调用方。切换到对应工具链或提供整库配置后须另行验证这些环境。
真实 IO 和 GPU 的设备终态、线程亲和释放须在下游接入时验证，阻塞对应后端验收。
以上不阻塞本地基础库验收，不作为跨平台发布结论。
