<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-004 指定图同步执行

基线为 `feature/jobs-foundation` 的 `54b2b5df`。对应 CJ06、CJ10。[公开头](../../include/caors/jobs/scheduler.h)新增导出自由函数 `execute_inline(graph)`，已有公开类型的布局不变。使用该符号的消费端需链接更新后的库。[使用说明](../reference/jobs.md#驱动与关闭)

[实现](../../src/caors/jobs/scheduler.cpp)为本次调用创建私有手动调度器。接纳仍由 `scheduler::submit` 在发布 Run 时通过 `busy.exchange(true)` 取得图的独占执行权。调用线程持有 Run 句柄，推进完全部就绪节点后读取终态。作业内的嵌套调用在接纳前返回。

[回归测试](../../tests/jobs/scheduler/manual_drive_test.cpp)覆盖调用线程身份、依赖顺序、空图和复用、无关图保持 pending、Busy 和嵌套拒绝。注入节点失败后，后继跳过，独立分支运行，调用方取得失败终态。

## 本机复验

以下构建及 CTest 均以 0 退出。Windows MSVC Debug 调度器套件通过 1/1，单线程 Web 协议套件通过 1/1。Web 终端先加载 emsdk 环境。

```powershell
cmake --build build/job-000-vs --config Debug --target caors_jobs_scheduler_test --parallel 3
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.jobs\.scheduler$' --timeout 90 --no-tests=error --output-on-failure
cmake --build build/jobs-preflight/web --target caors_web_protocol_test --parallel 3
ctest --test-dir build/jobs-preflight/web -R '^caors\.web\.protocol$' --timeout 90 --no-tests=error --output-on-failure
```

本批次未测性能、分配失败或 sanitizer。按本轮平台范围，Linux 六组留到 JOB-007 复核。可进入 JOB-005。
