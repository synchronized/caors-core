<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-005 定向推进

基线为 `feature/jobs-foundation` 的 `14687333`。为 CJ05 增加 `scheduler::pump(const job_run&, std::size_t)` 重载，沿用 CJ02 节点执行路径及 CJ10 的嵌套驱动限制。新增导出方法，公开对象布局与既有单参数重载保持兼容。[公共头](../../include/caors/jobs/scheduler.h) · [使用说明](../reference/jobs.md#驱动与关闭)

定向推进复用提交时已接纳的 Run。入口复制其共享指针并校验所属调度器，逐个节点在调度锁内认领、锁外执行。宿主在完成回调中替换原句柄后，本次调用仍持有原 Run。自动模式下，已入队的轮次可在终态之后回收。[实现](../../src/caors/jobs/scheduler.cpp)

[测试](../../tests/jobs/scheduler/manual_drive_test.cpp)覆盖零预算、关闭后的有限预算、无效及跨调度器句柄、嵌套拒绝、失败后跳过的节点不计费、无关图保持 pending，以及完成回调重提交时剩余预算仍属于原 Run。原生测试还通过 latch 固定前驱仍在途的时点，验证此时返回零。

## 本机复验

在已有构建目录执行以下命令，构建与 CTest 退出码均为 0。Windows MSVC Debug 调度器套件连续通过 10 次，单线程 Web 协议套件通过 1 次。Web 构建使用已加载 emsdk 的终端。

```powershell
cmake --build build/job-000-vs --config Debug --target caors_jobs_scheduler_test --parallel 3
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.jobs\.scheduler$' --repeat until-fail:10 --timeout 90 --no-tests=error --output-on-failure
cmake --build build/jobs-preflight/web --target caors_web_protocol_test --parallel 3
ctest --test-dir build/jobs-preflight/web -R '^caors\.web\.protocol$' --timeout 90 --no-tests=error --output-on-failure
```

本批次未运行 sanitizer 或性能测量。Linux 六组按平台范围留到 JOB-007，接纳故障注入与跨驱动一致性进入 JOB-006。
