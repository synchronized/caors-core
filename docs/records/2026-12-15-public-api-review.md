<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 公共 API 复核与日志消费

以 `a47f772b` 的[目标设计](../design/README.md)和公共头为基线，核对设计中的显式调用、命名表、候选拼写和现有测试。
日志包含本次变更。其他领域仅作接口和源码复核，未重跑全部行为或发布矩阵。

## 发现和处置

| 领域 | 对应实现及复核结论 |
| --- | --- |
| 日志 CDL23–25、41–53 | 基线的 format 只接受可调用对象。已补[级别方法、字面量格式串和结构化入口](../reference/diagnostics.md#频道和路由)。同步、静态和显式绑定共用调用方式。复杂排版使用自定义格式化回调。 |
| 数学 CMA24–26 | [四元数](../../include/caors/math/quaternion.h)提供旋转等价。头文件、用例和参考中未找到明确的欧拉角顺序契约。现有旋转等价测试无法验证 CMA25。引入角度转换时须明确轴序、内外旋、单位及奇异点规则，并补非交换旋转用例。当前不把 GLM 构造器默认为引擎约定，显示状态归 Gneiss。 |
| 预算 CBE24–25 | [budget_queue](../../include/caors/async/budget.h)只提供 acquire(bytes)。超当前上限即拒绝，降额后超限的等待也会结束。[测试](../../tests/async/runtime/budget_test.cpp)覆盖默认策略。尚无显式等待上限增长选项。若要支持，先确定该请求能否阻塞后续 FIFO，再验证增额、降额、取消和关闭。 |
| 异步 CAE66–84 | [when_all 与 when_any](../../include/caors/async/when.h)、[单消费者完成](../../include/caors/async/completion.h)有独立入口。[schedule_on 和 yield](../../include/caors/async/task.h)显式选择调度时机。不得由 co_await 推断换线程或下一帧。 |
| Jobs 与执行器 | [continuation_permit::adopt](../../include/caors/execution/executor_ref.h)借用预留对象。候选工厂没有按原名落地。分块使用 [partition_grain](../../include/caors/jobs/parallel.h)，域绑定使用 [job_run_options::domains](../../include/caors/jobs/scheduler.h)，驱动槽上限使用 job_driver_options::slots。没有证据要求同时保留候选包装名。 |
| 数据、Meta、序列化 | [命名表](../design/naming.md)中的 7 个 Caors 限定名均能在公共头定位。复合地址中的 instance_path 和 object_id 属于记录字段，见[位置和引用用例](../../tests/serialization/value/reference_graph_test.cpp)。[规范编码与指纹](../../include/caors/serialization/canonical.h)已有独立入口，是否增设持久化哈希输出仍属研究。 |
| Core、错误与字节存储 | [error](../../include/caors/base/error.h)区分 ok 与 failed，[报告](../../include/caors/core/diagnostic_report.h)提供拥有型条目。[byte_writer](../../include/caors/core/byte_writer.h)与[外部完成用例](../../tests/async/runtime/write_completion_test.cpp)区分写入、借用和完成。 |
| 平台与构建 | 环境查询实际入口为 [read_environment](../../include/caors/platform/environment.h)，失败类型为 std::error_code。目标设计里的 get_environment_variable 属候选拼写。平台、语言、警告、插桩和链接选择均可在 [CaorsBuild](../../cmake/CaorsBuild.cmake) 找到对应函数。 |
| Trace 与指标 | [捕获会话、Span、Instant、快照](../../include/caors/diagnostics/trace_buffer.h)和[计数、当前值、峰值](../../include/caors/diagnostics/counter.h)已有公共入口。静态 Tracer、导出与外部分析器按原研究项评估。 |

上述两处差距记录复核时的基线。后续对照[数学用例](../../tests/math/basic/math_test.cpp)和[预算用例](../../tests/async/runtime/budget_test.cpp)检查新增入口。

## 日志验证

- 以下本地检查均通过，未执行 Linux 或远端发布矩阵。
- Windows x64、MSVC、Ninja、共享 Release。CTest 运行日志、禁异常调用方正常与致命路径、动态模块生命周期共 4 项。模块卸载后核验宿主持有的文件名、函数名和行号。
- 独立安装组件工程运行 diagnostics、memory_diagnostics 两项，控制台接收端输出包含调用文件及行号。
- Emscripten 静态 Release 运行 Web 协议及两项无异常调用方测试。协议用例同时核对旧回调和新的级别方法。
- MSVC 编译探针接受合法字面量与延迟调用，分别拒绝占位符数量错误、孤立右花括号和缺失结尾空字符的静态频道。详见[日志用例](../../tests/diagnostics/logger/logger_test.cpp)。
