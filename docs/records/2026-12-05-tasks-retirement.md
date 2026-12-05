<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 旧 Tasks 退役验收

基于 `feature/foundation-redesign` 的 `acd1ff34`，将旧 Tasks 的仓内消费者迁至 Execution 与 Async。原型中的父子帧恢复路径已接入公开的 `task<T>`、根 scope 与 join 句柄；多等待者和外部生产者由共享完成通知承接。[迁移对照](../reference/tasks.md#从旧-tasks-迁移)

| 环境 | 实测结果 |
| --- | --- |
| Windows x64 MSVC Debug 共享库 | 全量 85 组 CTest 通过。Async 运行时、跨 DLL 帧和 DLL 回调寿命 3 组各重复 50 轮通过。宿主队列示例与两项基准入口均实际运行，仅作可运行性检查。 |
| Windows 安装包 | 使用新前缀安装，再复制到另一前缀重新配置独立工程。两处各 5 组 consumer 通过，覆盖已退役头缺席、公开执行器、跨执行器等待及外部完成通知。 |
| Emscripten 单线程 Debug | Node 的 Web 协议和帧寿命测试通过。安装包独立 consumer 通过。浏览器实际运行下一轮宿主事件循环并完成排队任务。无异常模式下的公共头编译探针通过。 |

DLL 用例对同一份夹具分别执行正常与取消路径，检查回调次数、载荷析构次数和卸载时观察到的析构顺序。运行时用例覆盖单操作和根 scope 取消、挂起后返回原执行器、关闭后的预留许可、多生产者竞争唯一终态、生产者放弃、分配失败及跨运行时拒绝。[DLL 用例](../../tests/platform/callback_lifetime/host.cpp) · [运行时用例](../../tests/async/runtime/runtime_test.cpp)

完整回归初次暴露了完成通知构造中的问题。MSVC 构建中生产端未取得共享状态，等待者得不到通知。分步构造生产端与等待端后，重新执行全量回归、压力用例与两处安装包验证。

```powershell
ctest --test-dir build/windows-msvc-debug -j 3 --timeout 30 --output-on-failure
ctest --test-dir build/windows-msvc-debug -R '^caors\.(async\.|platform\.callback_lifetime)' --repeat until-fail:50 --timeout 30 --no-tests=error
ctest --test-dir build/p08-execution-web -R '^caors\.(async.frame|web.protocol)$' --no-tests=error --output-on-failure
```

本批范围为 CAORS 本仓。Linux 原生与 sanitizer 验证留给平台矩阵；下游宿主迁移在 M09 验证。M07 的子 scope、超时组合和 Jobs 仍待实施。
