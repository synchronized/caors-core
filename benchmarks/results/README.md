<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Benchmark Results

本目录存放人工整理后的 release benchmark 摘要，用于观察同一环境下不同提交之间的性能趋势。

## 记录规则

- 只提交摘要，不提交完整 `ctrack` 控制台输出。
- 每份结果必须记录提交号、preset、编译器、系统、CPU、迭代次数和运行次数。
- 默认连续运行 3 次，表格记录三次结果和中位数。
- 表格中的 `median/iter` 使用中位数除以迭代次数，仅用于同一用例内部比较。
- 不同机器、不同编译器、不同 preset、不同迭代次数的结果不能直接比较。
- benchmark 结果不是测试门禁，只用于趋势分析和定位明显回归。

## 构建与测量入口

目标、构建命令、用例与统计范围统一见[Benchmark 指南](../../docs/engineering/benchmarking.md)。
本页维护结果格式与索引，不维护第二份运行指南。

## 可复测的性能基线

从下列记录选取输入规模、负载与计时口径，在目标提交重新测量。先核对可执行目标和接口是否仍然可用。并行编译等干扰条件下的单次测量不作为对照基线。

- [Jobs 阶段 B–F 扩展测量](2026-12-13-jobs-extensions.md)记录运行绑定、分块与子图、持续驱动及混合 Lane 的原生和 Web 结果。
- [JOB-008 Windows 与单线程 Web 静态图驱动成本](2026-12-12-jobs-drivers.md)
- [P05 满队列上的续体预约与交付成本](2026-12-06-greenfield-p05-continuations.md)
- [P03 原生类型编号查询成本](2026-12-06-greenfield-p03-identity.md)
- [P01 分配、地址索引与锁等待成本](2026-12-06-greenfield-p01-tracking.md)
- [Windows MSVC 原生身份登记表规模基线](2026-11-30-windows-msvc-native-identity.md)
- [Windows MSVC 驻留名称查询基线](2026-11-30-windows-msvc-string-name.md)
- [2026-08-05-memory-domain-observability](2026-08-05-memory-domain-observability.md)
- [2026-08-04-windows-clang-small-vector](2026-08-04-windows-clang-small-vector.md)
- [2026-08-03-windows-clang-size-class-pool-workloads](2026-08-03-windows-clang-size-class-pool-workloads.md)
- [2026-07-29-windows-clang-messagepack-baseline](2026-07-29-windows-clang-messagepack-baseline.md)

## 一次性对照、实验与版本报告

这些结果只解释当时的提交、环境和方案取舍。记录中涉及的接口和构建方式以当时的源码为准。

- [作业与诊断联合测量](2026-12-15-jobs-diagnostics.md)记录并行编译期间的三轮原生样本。
- [九项基础库研究](2026-12-15-foundation-research.md)复算历史样本，对照日志、追踪、规范编码和批量数学负载。
- [v0.9.0 与 v0.10.0 游戏底座的同机对照](2026-12-08-v010-foundation-release.md)
- [Jobs 节点临时内存改动前后的作业图延迟](2026-12-07-jobs-scratch.md)
- [v0.8.0 与 Foundation 候选的同机基线](2026-12-06-windows-msvc-foundation-release.md)
- [Windows MSVC 冻结属性借用成本](2026-12-05-windows-msvc-property-borrow.md)
- [2026-10-20-windows-clang-provider-snapshot](2026-10-20-windows-clang-provider-snapshot.md)：Windows Release 三轮对比；固定 Linux 性能复验未完成。
- [2026-10-19-windows-clang-task-scheduler](2026-10-19-windows-clang-task-scheduler.md)
- [2026-08-07-windows-clang-task-coroutines](2026-08-07-windows-clang-task-coroutines.md)
- [2026-08-07-windows-clang-resource-coroutines](2026-08-07-windows-clang-resource-coroutines.md)
- [2026-08-05-windows-clang-registry-resources-a4f5ba1](2026-08-05-windows-clang-registry-resources-a4f5ba1.md)
- [2026-08-03-windows-clang-size-class-pool-adaptive](2026-08-03-windows-clang-size-class-pool-adaptive.md)
- [2026-08-03-windows-clang-size-class-pool-49d94a1](2026-08-03-windows-clang-size-class-pool-49d94a1.md)
- [2026-07-31-windows-clang-meta-wrapper-22497cb](2026-07-31-windows-clang-meta-wrapper-22497cb.md)
- [2026-07-27-windows-clang-benchmark-7015a59](2026-07-27-windows-clang-benchmark-7015a59.md)
- [2026-07-23-windows-clang-benchmark-f4f2bba](2026-07-23-windows-clang-benchmark-f4f2bba.md)
- [2026-07-23-windows-clang-benchmark-a83c174](2026-07-23-windows-clang-benchmark-a83c174.md)
- [2026-07-21-windows-clang-benchmark-ec11212](2026-07-21-windows-clang-benchmark-ec11212.md)
- [2026-07-21-windows-clang-benchmark-4f5a18c](2026-07-21-windows-clang-benchmark-4f5a18c.md)
- [2026-07-21-windows-clang-benchmark-096e064](2026-07-21-windows-clang-benchmark-096e064.md)
