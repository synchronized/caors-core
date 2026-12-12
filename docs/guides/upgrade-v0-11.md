<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 从 v0.10.0 升级到 v0.11 Jobs 基础驱动

从候选源码重新构建并安装 CAORS，让游戏、工具和插件使用同一安装前缀的头文件、导入库和运行库。公共头仍为 `caors/jobs/scheduler.h`，CMake 仍链接 `caors::jobs`。已经通过执行器构造 `scheduler` 并调用 `submit` 的游戏可以保留这条路径。Windows 共享构建须将配套的 `caors.dll` 放在程序目录或进程的 DLL 搜索路径。[构建与安装](build.md)

## 选择游戏循环的推进方式

| 游戏侧需求 | 用法 |
| --- | --- |
| 一批 CPU 工作交给线程池 | 沿用 `scheduler{executor_ref{pool}}` 和 `submit(graph)`，宿主保活线程池直到调度器排空。 |
| 每帧给指定图几个节点的预算 | 持有 `scheduler jobs{manual_drive}`，只提交一次并保留返回的 `job_run`。之后每帧调用 `jobs.pump(run, 4)`。 |
| 调用返回时就需要这张图的结果 | 调用 `execute_inline(graph)`，检查返回的错误或终态。同一张图及其副本共享执行权。 |

预算 4 表示最多执行四个就绪节点，耗时取决于节点本身。定向推进返回零时，用 `run.ready()` 判断是否已经结束；对已完成的 Run，用 `run.status()` 区分成功、取消和节点失败。要让多个活动图轮流推进，继续调用单参数 `jobs.pump(4)`。同一拓扑可在前一次运行进入终态后复用。[驱动与关闭](../reference/jobs.md#驱动与关闭)

## 接纳失败和关闭

- 同图重复提交或 Inline 执行遇到 `busy` 时，等正在运行的图进入终态后再重试。定向推进传入其他调度器的句柄会返回 `invalid`，作业内嵌套驱动会返回 `forbidden`。节点调用 `ctx.fail()` 后，已接纳的图最终报告 `job_status::failed`。
- 关闭手动调度器后，宿主继续推进已接纳的 Run，直到 `jobs.drained()`。Web 游戏应在后续事件循环里继续轮询；`wait()` 和 `help_until()` 在单线程 Web 返回 `forbidden`。若使用 `await_job`，还要推进等待方的执行器，使协程得以恢复。
- 启用异常且需要从内存耗尽中恢复时，在提交边界处理标准分配传播的 `std::bad_alloc`，并检查执行器预留席位返回的错误。接纳失败后可以用原图重试。[接纳契约](../reference/jobs.md#创建与提交)

可运行的[独立组件消费用例](../../tests/installed_package/components/jobs.cpp)覆盖自动、Inline 和按预算推进。平台范围、源码候选状态与发布前缺口见[版本页](../versions/v0.11.0.md)。
