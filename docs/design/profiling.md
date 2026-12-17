<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Tracy 性能分析目标设计

本文记录可选 CPU 性能分析的设计约束和待验证边界。配置、消费与示例见[性能分析指南](../guides/profiling.md)。
现有能力见[诊断与追踪](../reference/diagnostics.md)和[作业调度](../reference/jobs.md)。
如何判定方案可用，见[接入与验收条件](profiling-validation.md)。

**目标**　在原生开发构建里定位一批工作为何耗时，并能按需深入到任务节点。未启用采集时，普通消费者继续沿用已有依赖和执行路径。第一次验收应能在同一条时间线上看到独立宿主、Caors 执行批次和 Jobs 节点。

## 为什么保留两条观测路径

[scoped_zone 与 trace_sink](../../include/caors/diagnostics/trace.h) 在作用域结束后交付完整区间。[执行观察器](../../include/caors/execution/work_observer.h) 和 [Jobs 观察器](../../include/caors/integration/jobs_diagnostics.h) 也在工作返回后通知。此时才打开 Tracy Zone，测到的是接收回调自身，原始嵌套已经丢失。

| 决策 | 保留的能力 | 新增或限制 |
|---|---|---|
| PRF01 | Diagnostics 的 Logger、Counter、Gauge、Peak 及错误通道 | 引擎状态和终态由业务持有。丢样、关闭、未连接都不影响判定 |
| PRF02 | [trace_buffer](../../include/caors/diagnostics/trace_buffer.h) 的 zone、span、instant 和显式关联 | 逻辑操作可跨线程。Tracy CPU Zone 只围住同线程真实执行，不回放 completed 事件 |
| PRF03 | 现有 ctrack 与基准程序 | 继续用于独立基准。Tracy 用于整机运行时间线，不替换 ctrack |
| PRF04 | 现有 observer、measure_waits、trace_buffer 开关 | 启用 Tracy 不隐式创建接收端、启用等待统计或改变回调次序，不扩展 trace_sink 虚表 |

例如，一次资产加载历时 40 ms，其中解码执行 3 ms，等待主线程 25 ms。逻辑 Span 描述这 40 ms，解码 Zone 只显示 3 ms。等待时间由已有业务时间点计算。不得把挂起时间计入解码，也不得把嵌套区间之和当作帧耗时。此例仅说明度量口径。

## 组件及构建边界

### PRF05　独立的 caors::profiling

提供可独立消费的 INTERFACE 目标，头文件为 `include/caors/profiling/profiling.h`。最小消费者只请求 profiling 即可编译、链接及运行，无需链接 Caors Runtime、Diagnostics、GLM 或 ctrack。首版不新增物理 Profiler 库、运行时管理器、虚接口或注册表。

独立消费方式如下。

```cmake
find_package(caors CONFIG REQUIRED COMPONENTS profiling)
add_executable(probe main.cpp)
target_link_libraries(probe PRIVATE caors::profiling)
```

依赖方向为宿主埋点目标及 Caors 物理库私有消费 profiling，profiling 在启用时依赖 Tracy Client。严禁 profiling 经 caors::base 或聚合目标回到物理库。源码树允许父工程构建其他目标，独立性按消费目标的真实编译和最终链接验证。安装树单独请求 profiling 时应跳过无关运行库依赖解析。

### PRF06　版本及来源

[caors-build](https://github.com/synchronized/caors-build) 继续只提供通用解析、缓存和离线机制。caors-core 在其 [catalog](../../cmake/caors_dependency_catalog.cmake) 维护默认固定版本、提交、归档摘要与许可记录，沿用 [provider](../../cmake/caors_dependency_providers.cmake) 机制。宿主在进入子目录前协调共同版本、来源、Client 类型及选项。

先复用已验证兼容的目标。若已有目标的版本、头文件、启用状态、连接方式或链接类型冲突，报告实际值与预期值，禁止再创建一份。缺证据时通过固定来源、配置元数据及探针补证。不得默认信任同名目标。安装消费者不在配置时联网下载。具体版本见依赖清单。

### PRF07　构建配置

| 配置 | 可选值 | 默认及作用 |
|---|---|---|
| CAORS_PROFILING_BACKEND | NONE、TRACY | NONE。最高优先级，NONE 时所有埋点消除 |
| CAORS_PROFILING_LEVEL | BASIC、DETAILED | BASIC。DETAILED 包含 BASIC |
| TRACY_ON_DEMAND | ON、OFF | Caors 创建 Client 时建议默认 ON，宿主可显式选 OFF 持续采集。复用目标时遵循协调后的同一策略 |

配置在生成构建树时确定。第三项沿用上游选项，不再增加同义开关。TRACY 模式须核实 Client 及埋点翻译单元真正启用 TRACY_ENABLE。不得通过全局宏或强制覆盖父工程缓存实现。非法枚举或不支持的显式组合应在配置期明确失败。

- NONE 不因本能力解析、下载或链接 Tracy。宿主自行引入 Tracy 不得反向激活 Caors 埋点。
- 按需连接只记录连接后的有效区间，不承诺补回历史。未连接仍可能存在客户端线程、连接检测及初始化成本。持续采集用于启动期分析。退出不依赖查看器连接或确认。
- Native Debug 及带符号的优化构建可启用。正式分发由宿主禁用。Emscripten 首版使用 NONE，显式 TRACY 给出诊断。无头构建不依赖窗口、图形设备或 Present。
- 开发默认仅本机采集，按锁定版本核验监听、广播和源代码传输配置。远程开放另行决定。

### PRF08　安装、ABI 与模块

沿用[跨编译模块边界](../concepts/module-boundary.md)与[接口稳定性约定](../reference/api-stability.md)。
Tracy Client 的唯一性与 CAORS Runtime 的共享要求分别验证。

[当前组件拓扑](../../src/CMakeLists.txt) 采用单一物理库加逻辑组件。普通目标不继承 Tracy 私有宏、头文件或警告。若已插桩的静态 Caors 仍需链接 Client，由导出目标传递必要的最终链接依赖。共享构建须部署运行时依赖。仅关闭下游埋点不会消除预编译库已有的依赖，反之也不能恢复上游已编译掉的埋点。

可按模块选择是否显式接入。配置差异不得改变公共布局、导出签名、模板或 inline 定义。首版只在受控实现文件中加入配置相关埋点。不得通过可选宏改变同一外部链接定义，避免违反 C++ 单一定义规则。

### PRF09　进程唯一实例及卸载

| 部署 | 决策 |
|---|---|
| 单一最终可执行文件，全部静态归并 | 可使用一个静态 Client |
| 多个参与采集的 DLL、共享对象或动态 Gameplay | 统一消费同一共享 Client，验证加载路径、符号解析和实际实例数 |
| 可卸载模块 | 首版默认不在其内部放置可能被延迟引用的描述符。由常驻宿主包围调用边界 |

Client 类型由最终部署决定，不能简单跟随 CAORS_LIBRARY_TYPE。Client 存活覆盖所有采集调用。卸载前必须证明名称、文件、函数及源码位置等引用在后续查询时仍有效，单纯结束 Zone 或复制名称不足以证明安全。未获证据时保留宿主边界方案，不为采集永久保活模块。停止接纳和排空沿用原有生命周期。

## PRF10　有限封装

接入方统一使用同一组宏。名称为长期有效的静态字符串，首版名称参数使用字符串字面量。实现将源码位置保留在调用点。禁止在业务公共接口暴露 Tracy 类型。各映射须对锁定版本编译核验。

| 宏 | BASIC | DETAILED | 语义及映射 |
|---|---|---|---|
| CAORS_PROFILE_FUNCTION() | 开 | 开 | 当前函数区间，ZoneScoped |
| CAORS_PROFILE_SCOPE(name) | 开 | 开 | 同步命名区间，ZoneScopedN |
| CAORS_PROFILE_DETAIL_SCOPE(name) | 关 | 开 | 单次细粒度同步调用，ZoneScopedN |
| CAORS_PROFILE_FRAME_MARK() | 开 | 开 | 唯一宿主主帧标记，FrameMark |
| CAORS_PROFILE_PLOT(name, value) | 开 | 开 | 已有数值快照，TracyPlot |
| CAORS_PROFILE_THREAD(name) | 开 | 开 | 线程入口命名，核实原生接口复制及长度语义 |
| CAORS_PROFILE_MESSAGE(text) | 开 | 开 | 低频、静态文本事件，TracyMessageL |

以下伪代码展示区间的词法范围。

```cpp

void process_batch() {
    CAORS_PROFILE_SCOPE("jobs.pump");
    for (auto& job : ready_jobs) {
        CAORS_PROFILE_DETAIL_SCOPE("jobs.node");
        job();
    }
}
```

区间宏在调用者作用域结束时关闭，不能包在立即结束的内部块。每个词法块只放一个区间宏，嵌套时显式加花括号。关闭的宏不读钟、不构造对象、不求值参数。开启后数值表达式至多求值一次。业务逻辑不得依赖参数求值，禁止在宏内递增业务计数或推进任务。

## PRF11　名称、指标与数据边界

- 固定名称采用 `领域.操作`，如 `execution.poll_batch`、`jobs.node`、`asset.decode`。指标带单位，如 `memory.asset.bytes_in_use`、`io.in_flight_count`、`jobs.queue_wait_us`。同名曲线始终使用同一单位和类型。
- 线程名复用现有线程命名来源。动态线程名只有在核实复制及寿命后使用，否则使用固定名称。避免无界字符串表和每次任务格式化。
- 不拼接路径、URL、对象地址、用户输入或 GUID。关联使用现有 trace、span、parent、correlation 及领域身份，不改变工作项结构。业务数据保护与编译器嵌入的源码路径分开核验。
- 采样已有快照，优先由宿主周期性发布。无快照便不生成曲线。采集失败不伪造零值，不作为同步或调度依据。

## 采集矩阵

### PRF12　Execution 与 Jobs

| 位置 | 等级 | 精确范围 |
|---|---|---|
| Worker 入口 | BASIC | 复用已有线程名，启动时一次。禁止覆盖常驻线程整个循环 |
| manual_executor 的 poll_batch | BASIC | 一次批次尝试，包括取锁、空批次和重入返回。实际调用数以详细区间为准。不再给 poll、poll_n、poll_for 逐层加区间 |
| bounded_queue 的 driver callback | BASIC | 锁外调用 callback 的区间，名为 execution.driver。若内部仅转发同一 Shared Driver 批次，首版沿用这一层 |
| 手动 pump 与自动 pump | BASIC | 每次实际推进循环一个 jobs.pump。转发包装和执行器外层不重复标同一个批次 |
| 普通 item() | DETAILED | execution.work_item。覆盖有无 observer 两条路径，排除席位回收、捕获析构和 completed 回调 |
| run_state::execute | DETAILED | jobs.node 只包围 `jobs[id]` 的调用，覆盖共享驱动、自动、手动及指定执行域路径 |

BASIC 不保证每一条普通工作项都在时间线上单独可见。执行器与节点存在真实嵌套时允许同时显示，父区间是包含耗时。锁内不做新分配、格式化或采集回调。批次总时长可能包含内部锁等待，不能标作纯计算时间。提交、领取、唤醒、每次容器访问默认不打点。

### PRF13　协程与跨线程操作

[task.h](../../include/caors/async/task.h) 的 detail::resume 是公共 inline 实现，包含分段对称转移。一次底层 resume 调用可能执行多个协程。首版保留该实现，观察执行器和可控同步业务段。禁止普通 Zone 跨可能挂起的 co_await、co_yield 或跨线程回调。禁止为观测引入额外 resume、yield 或修改 promise。

逻辑寿命由原有 Span 承担。多个等待者共享一次生产时，分别观察等待者与生产者。取消一个等待者不能结束底层 IO。排队、挂起、执行区间可能重叠，缺失关联时标明不可观测。Resume Batch、Fiber 等仅在真实缺口和公共定义一致性得到验证后另议。

### PRF14　专项分析及后续衔接

- 内存首版只允许宿主读取现有 tracking_resource 统计并低频发布。逻辑申请、池保留、系统提交分别命名，禁止相加。暂缓逐次 Alloc/Free、全局分配器替换、锁追踪与调用栈专项。无对应实现时不增加空配置。
- Granit 持有 GPU Context、时间戳、查询回收与校准。不得用 CPU 提交耗时代替 GPU 数据，也不让普通帧等待结果。专有 API 限实际适配层。
- Gneiss 在唯一真实宿主帧边界调用一次 FRAME_MARK。固定步数、视图数、额外 poll、关闭推进均不新增帧。无帧服务无须伪造帧。具体业务埋点由下游独立交付。

## PRF15　验收依据

[验收矩阵](profiling-validation.md#验收矩阵)覆盖独立组件、可选依赖、七个宏、Execution 与 Jobs 埋点、跨模块捕获和性能对照。
首版用独立宿主和常驻测试库验证部署，无需等待 Granit 或 Gneiss 接入。

| 暂缓项 | 原因与恢复条件 | 对首版验收的影响 |
| --- | --- | --- |
| 公共协程恢复函数与 Fiber | 先证明区间归属及跨模块定义一致，再评估细化收益 | 不阻塞，首版只观察执行器和同步业务段 |
| 插件内部静态描述符 | 需要卸载后的寿命证据 | 不阻塞，常驻宿主的调用边界必须安全 |
| 逐次内存分配、锁与调用栈 | 需先用基准定位瓶颈并核实成本和分层归属 | 不阻塞，允许发布已有统计快照 |
| GPU、Web 采集与引擎业务埋点 | 由实际接入方核验后端和平台能力 | 不阻塞，Web 关闭路径仍需验证 |
