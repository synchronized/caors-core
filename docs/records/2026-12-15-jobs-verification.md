<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 作业扩展专项复验

[实施计划](history/caors-implementation-v0264.md#m5-jobs)的 CAORS-100 汇总下列 25 项。
JOB-000–009 仍按[原记录](2026-12-12-jobs-platform-acceptance.md)归档。

本地 `75c12881` 的 Windows MSVC 共享 Debug 整库 CTest 145/145，
Emscripten 静态 Release 13/13，Chrome 158 浏览器宿主通过。
Web 整库及调用方另以 `-fno-exceptions` 构建并运行 caors.no_exceptions.consumer，
验证正常分片、容量拒绝及取消。本轮增加原生线程池席位用例后，
`2a9e74d9` 的 caors.jobs.scheduler、caors.execution.manual_executor 和
caors.execution.thread_pool 以 CTest `--repeat until-fail:10` 各通过十次。
Web 仅覆盖[单线程清单](../../tests/web/CMakeLists.txt)，不含原生线程池。
远端检查对应最终 PR 提交，固定版本验证另按发布清单进行。

## 接纳与算法

依据[绑定与算法](../../tests/jobs/scheduler/binding_test.cpp)、
[调度器](../../tests/jobs/scheduler/scheduler_test.cpp)、
[接纳分配故障](../../tests/jobs/admission/allocation_test.cpp)及
[无异常调用方](../../tests/no_exceptions/main.cpp)。

| ID | 本地复验通过的契约 |
|---|---|
| JOB-010 | 类型约束拒绝不匹配参数，显式借用与只移动拥有值分别执行。 |
| JOB-011 | 同图忙时手动、一次性、持续及内联入口保留绑定。新运行可换参，历史句柄不延长参数寿命。 |
| JOB-012 | 尾块为半开区间。块内使用节点临时资源，取消后本块可观察，后续块停止。 |
| JOB-013 | 片段端点接入父图。逐分配失败后检查原有拓扑仍可用。 |
| JOB-014 | 拒绝部分重叠，原位执行两种扫描，固定块序归约覆盖空输入和取消前的输出保护。 |
| JOB-015 | 结合片段和 joined 分配失败扫描、无异常合法及拒绝路径、下文复用与分块测量。无异常模式不承诺恢复任意堆耗尽。 |

## 执行器和驱动

依据[席位适配](../../tests/execution/manual_executor/lane_contract_test.cpp)、
[线程池](../../tests/execution/thread_pool/thread_pool_test.cpp)和
[基线竞争](../../tests/jobs/scheduler/baseline_test.cpp)。

| ID | 本地复验通过的契约 |
|---|---|
| JOB-020 | adopt 仅借用已预留的稳定地址，无新增分配。有效工作项只兑现一次，未消费时归还。资源与代码由适配器保活。 |
| JOB-021 | 满队列保留工作项，关闭后兑现预留续体并排空。并发生产与关闭由底层线程池覆盖。 |
| JOB-022 | 空闲与运行中重复唤醒合并，跨线程唤醒后再执行，有限轮次可重排队，停止后拒绝唤醒。 |
| JOB-023 | 空闲驱动计入排空，关闭池后显式停止，基础执行器无需提供持续驱动。 |
| JOB-024 | 两个全局席位允许两张图并行，每张图最多一个自动推进者。长链复用席位，关闭后兑现。 |

## 子图

依据[子图测试](../../tests/jobs/scheduler/joined_test.cpp)、
[失败策略](../../tests/jobs/scheduler/manual_drive_test.cpp)及前述调度与分配故障测试。

| ID | 本地复验通过的契约 |
|---|---|
| JOB-030 | 默认拒绝、同时存活、逐次累计和深度限制。拒绝的孙图可单独复用。 |
| JOB-031 | 父回调退出后发布子图，父后继观察全部结果。嵌套临时资源回滚由调度器用例覆盖。 |
| JOB-032 | 关闭后在原预算内继续接纳，父失败不发布，子失败传至根，自动取消等待旧轮次排空。 |
| JOB-033 | 三种驱动对七项按三项分块，尾块仅执行一次。故障扫描检查失败不留半子图。 |

## Lane 与执行域

依据前述席位及线程池测试、[跨域测试](../../tests/jobs/scheduler/domains_test.cpp)、
[三轮原生测量](../../benchmarks/results/2026-12-15-jobs-diagnostics.md)及
[历史原生与 Web 对照](../../benchmarks/results/2026-12-13-jobs-extensions.md)。

| ID | 本地复验通过的契约 |
|---|---|
| JOB-040 | 非法权重和并发度被拒绝。追加 32 个 Lane 后原地址可用，满载不影响默认队列。 |
| JOB-041 | 加权机会按轮次计，线程池单 Lane 达到上限时其他队列仍可执行。 |
| JOB-042 | Lane 与池关闭后保留原许可和空闲驱动，释放后停止。 |
| JOB-043 | Web 走单线程选择，poll_n(1) 逐次推进。 |
| JOB-044 | 混合长短工作项分别统计 P95、P99、吞吐和回调占比。已有工作项占满额度时仍能定向协助 Preferred 节点。 |
| JOB-050 | 必需域缺失、重复、默认域冒充显式域和越界域均拒绝，修改绑定后可重提。 |
| JOB-051 | 后一域满载时归还早先许可。跨域后继观察前序写入，多域可共享宿主。 |
| JOB-052 | Required 禁止外部推进及内联，多域禁止等待和协助至终态，Preferred 可定向推进。 |
| JOB-053 | 子图默认继承父域，拒绝非法映射及把 Required 映射到无目标域，随后合法映射仍可用。 |
| JOB-054 | 三种驱动下关闭并取消跨域图，后继未执行，终态回调一次且宿主排空。 |
