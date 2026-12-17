<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Tracy 接入边界与验收条件

本页定义[性能分析目标设计](profiling.md)的验证方法。各项通过情况以相应提交的实际验证结果为准。
当前构建行为见[构建指南](../guides/build.md)，运行库与插件遵循[跨编译模块边界](../concepts/module-boundary.md)。

## 验证范围

| 验证项 | 依赖证据 | 相关实现或测试入口 | 对应设计 |
|---|---|---|---|
| CP00 对照基线 | 无 | [构建预设](../../CMakePresets.json)、[构建入口](../../CMakeLists.txt) | PRF01–PRF04、PRF15 |
| CP01 依赖探针 | CP00 | [catalog](../../cmake/caors_dependency_catalog.cmake)、[providers](../../cmake/caors_dependency_providers.cmake)、vendor | PRF06、PRF07、PRF09 |
| CP02 组件与宏 | CP00，TRACY 路径需 CP01 | [src/CMakeLists.txt](../../src/CMakeLists.txt)、候选公共头 | PRF05、PRF07、PRF10、PRF11 |
| CP03 安装消费 | CP02 | [caorsConfig.cmake.in](../../cmake/caorsConfig.cmake.in)、[消费测试](../../tests/installed_package/CMakeLists.txt) | PRF05、PRF08、PRF09 |
| CP04 执行器 | CP02 | [bounded_queue.cpp](../../src/caors/execution/bounded_queue.cpp)、[thread_pool.cpp](../../src/caors/execution/thread_pool.cpp) | PRF04、PRF11、PRF12 |
| CP05 Jobs 与异步边界 | CP04 | [scheduler.cpp](../../src/caors/jobs/scheduler.cpp)、[task.h](../../include/caors/async/task.h) | PRF02、PRF04、PRF12、PRF13 |
| CP06 真实采集与部署 | CP03、CP05 | tests、examples、独立宿主和常驻测试库 | PRF07–PRF14 |
| CP07 成本对照 | CP00、CP06 | [benchmarks/CMakeLists.txt](../../benchmarks/CMakeLists.txt)、[基准指南](../../docs/engineering/benchmarking.md) | PRF03、PRF14、PRF15 |
| CP08 回退与兼容 | CP03、CP06 | [安装消费](../../tests/profiling/CMakeLists.txt)、[基准记录](../../benchmarks/results/README.md) | PRF01–PRF15 |

## 接入与观测边界

### CP00　保留原始对照

使用同一基线上的原始二进制和待评估构建，固定工作负载、平台、编译器、生成器、依赖来源及优化配置。
记录原有测试失败、缺失环境以及工作树差异，确保对照可重建。原始基准须在插桩前取得，不能用新版本的 NONE 代替原始实现。

### CP01　固定 Tracy 并完成最小探针

1. 依据 [Tracy 发布页](https://github.com/wolfpld/tracy/releases)、[CMake 入口](https://github.com/wolfpld/tracy/blob/master/CMakeLists.txt) 和 [官方手册](https://github.com/wolfpld/tracy/blob/master/manual/tracy.tex) 选取兼容发行版。核验许可证原件、tag 对应提交、归档 URL、实际 SHA-256、CMake 最低版本和工具链。依赖清单应给出可审核的固定来源。禁止浮动分支、虚构摘要或降低宿主最低版本约束。
2. 复用 [CaorsBuild](https://github.com/synchronized/caors-build) 的目录默认值、宿主覆盖、缓存与离线策略。NONE 不执行 Tracy 获取逻辑。核实 caors_add_dependency 默认 EXCLUDE_FROM_ALL 对安装的影响。需要独立安装上游时按其支持方式进行，验证 Client 的实际安装结果。
3. 实测 Tracy::TracyClient 或锁定版本等价目标、TRACY_ENABLE、TRACY_ON_DEMAND、静态与共享选择、导入导出、仅本机监听、关闭广播与源码传输。检查宿主已提供目标、父子目录重复引入、源码和预装包三种情况。发现不兼容时列出冲突字段。不能静默创建第二份 Client。
4. 最小原生程序发出主帧、两个嵌套区间、线程名、曲线和消息。用匹配版本的查看器或 capture 工具取证。构建成功但无真实 capture 时，将本项拆为编译通过与采集未验证。

### CP02　组件与宏

- 新增独立 INTERFACE 目标，设定导出名和构建树别名 caors::profiling。复用合适的目标辅助函数，但不经 caors_base 回链物理库。只按需传播 profiling 自身所需的包含路径、语言要求、定义和 Client 目标。Caors 物理库私有消费。
- 实现设计表中全部七个宏。先写 NONE 路径和 BASIC 屏蔽详细区间的测试，再接通 Tracy。THREAD、MESSAGE 的长度、终止符、内存寿命由真实 API 验证。必要时拆私有 detail 头并确保安装齐全。
- 增加只含该公共头的独立编译测试。嵌套作用域、提前返回、启用异常时退出、同一函数的相邻块均可编译。NONE 下用递增表达式断言参数未求值。检查预处理结果或对象符号，防止隐藏读钟或后端调用。
- 不新增正式运行时对象。测试计数器仅允许在测试目标中使用。不得改造现有 Diagnostics 来强行承载 Zone。

### CP03　可重定位的安装包

1. 更新组件识别、目标导出、头文件安装和必要的条件依赖解析。现有配置先引入 Runtime/Foundation，单独请求 profiling 时须检查是否连带查找无关依赖。按需拆分导出集，保证被依赖目标先可用。
2. 新建最小消费者，仅 `find_package(caors CONFIG REQUIRED COMPONENTS profiling)`，链接 `caors::profiling`。安装到临时前缀后迁移到另一目录，清空对源码路径和原安装前缀的隐式引用，再从独立工程配置、链接、运行并检查链接行。
3. 同一工程先请求 base 后请求 profiling，再反向测试。覆盖兄弟目录、已有聚合消费者及未知组件。确认不会因首次加载缓存而丢失后续组件。
4. 在已插桩静态 Caors 上增加只调用 Runtime 工作的消费者，保证最终链接按需解析 Client 且消费者看不到私有宏。共享构建检查实际加载依赖。仅 profiling 消费者不得链接 Caors 物理库。NONE 消费者在无 Tracy 安装环境能工作。

### CP04　Execution

| 符号 | 变更 | 不变量 |
|---|---|---|
| thread_pool 的 worker 入口 | BASIC 复用已有命名来源一次 | 保留系统线程名、worker 身份与 join 次序 |
| bounded_queue::poll_batch | BASIC 覆盖一次轮询尝试，含空轮询与重入返回 | 不在 poll、poll_n、poll_for 重复记录。区间开闭置于持锁区外，不改变预算起点 |
| Driver 的 execute | BASIC 仅包围解锁后的 callback() | stopping 路径不伪造调用。完成观察与重排逻辑保持原顺序 |
| bounded_queue::execute_front | DETAILED 只包围 item() | observer 有无都覆盖。不得把 recycle、捕获对象析构或 completed 放进工作项区间 |

保留原有条件读钟和锁语义。若需要避免两处分支重复代码，可使用本地同步调用辅助函数。不要为采集改写队列锁、分配流程或工作项布局。对照 [Trace 行为测试](../../tests/diagnostics/trace/trace_test.cpp) 检查嵌套执行、同线程重入、并发交付及关闭时的回调寿命。

### CP05　Jobs 与协程

- 检查 scheduler::pump 两个重载、自动 pump lambda、shared_turn、dispatch_domains 和 run_state::execute。手动及自动批次在实际循环处添加 jobs.pump。共享 Driver 已经由 execution.driver 表示时不再重复标记。指定域直接运行节点无需伪造批次。
- 在 `jobs[id]` 的调用外围添加 DETAILED 的 jobs.node。保持 admitted、ready、begin、end、failed、has_wait_times 口径。不要把 observer->completed 或后续依赖释放放进节点采集区间。
- 检查 [resume_batch](../../include/caors/async/task.h) 及相关测试，不直接修改公共 inline 恢复函数。用现有异步测试构造内联转移、跨执行器恢复、取消与拒绝。验证线程内区间平衡、无重复恢复，等待者终态和原始结果保持一致。
- 验证关闭 Diagnostics 时没有新增 observer、trace_buffer、计时读数或等待数组。启用已有 Diagnostics 后重复执行，计数和事件关系应一致，不要求耗时数值相等。

### CP06　采集样例与跨模块验证

使用[独立测试宿主](../../tests/profiling/host.cpp)驱动以下序列，操作见[采集指南](../guides/profiling.md)。按需模式先建立连接并预热，再进入可识别的样本区间。连接等待只允许由测试工具在外部控制，不得引入生产路径。

1. 真实推进两轮，每轮由宿主发一次主帧标记。加入额外 poll 和关闭推进，均不打主帧标记。按标记次数验收，不用查看器上首尾可能不完整的帧数代替。
2. 用一个受控手动批次运行三个实际节点，另走一次 Shared Driver。BASIC 能看到批次，看不到 jobs.node。DETAILED 中受控三节点批次恰有三个节点区间。工作项数量按实际调度记录，不假设与节点一一对应。
3. 在独立线程工作并记录线程名、固定文本和一条已有统计曲线。让可选常驻测试 DLL 与宿主各发一个可辨认的区间。检查二者在同一捕获、进程模块列表及链接图中只使用一个 Client。
4. 覆盖未连接退出、采集中断连及重新连接。持续模式验证启动阶段。可卸载测试模块仅由宿主包围入口，卸载后继续采集和退出。未验证描述符寿命前不开放插件内部静态埋点。
5. 保存工具版本、捕获文件位置、事件名称、观察区间、计数和缺样说明。不把原始捕获、内部路径、敏感文本或大文件自动提交到仓库。

### CP07　成本对照

同一硬件、优化编译器、任务拓扑、迭代次数、线程数、原有观察器与等待配置。原始基线和 NONE 用同一外部计时方式。建议每组预热后至少运行五轮，交错顺序，记录背景负载和原始结果。样本不足时不生成尾分位数。

| 组 | 构建及连接 | 主要比较 |
|---|---|---|
| A | 改动前同一基线 | 参考值 |
| B | NONE | B 对 A，关闭影响 |
| C | TRACY + BASIC，按需未连接 | C 对 B，待机开销 |
| D | TRACY + BASIC，已连接并采集 | D 对 C，常规记录成本 |
| E | TRACY + DETAILED，已连接并采集 | E 对 D，逐任务成本 |

优先复用 caors_scheduler_benchmarks 的 manual.post_poll、manual.post_poll.trace、pool.roundtrip，及静态构建的 caors_jobs_driver_benchmarks。按实际可用性覆盖同一小型异步恢复和分配负载。共享构建不强制生成仅静态可用的基准。保留 ctrack，不用它替代真实采集证据。

报告中位耗时、吞吐量、可得的峰值内存、捕获大小和丢样。若记录了足够的单次延迟样本，再提供 P95/P99。耗时差异按 (新值 / 参考值 − 1) × 100% 计算，分母为零时只列绝对变化。不要以未连接结果代表已连接成本。发现异常先复测、分离干扰，再减少冗余埋点。

### CP08　回退与兼容

使用干净目录将后端设为 NONE，重建上游及消费者，复测 V01、V04、V06。
应能移除 Tracy 开发包及运行时库，保留原有日志、诊断、基准和业务行为，无需迁移存档、协议或任务数据。
已插桩的预编译库需要重新构建，单独修改下游开关不能验证回退。

## 验收矩阵

| 编号 | 任务 | 可观察的通过条件 |
|---|---|---|
| V01 | CP00、CP02 | 干净 NONE 不获取 Tracy，七个宏关闭且参数不求值，原有测试无新增失败 |
| V02 | CP01、CP02 | TRACY 两个等级及持续模式通过探针。配置冲突、未知选项值、错误摘要和离线缺包给出明确失败 |
| V03 | CP01、CP03 | 父工程兼容目标复用，离线缓存命中成功，不兼容目标被拒绝，无重复 Client |
| V04 | CP03 | 源码树和迁移后的安装树单独消费 profiling 成功，普通组件与重复 find_package 正常，静态最终链接及共享部署均验证 |
| V05 | CP04 | 手动、串行、线程池、Driver 在有无 observer 下执行次数一致，区间闭合正确，关闭无新增阻塞 |
| V06 | CP05 | 四种 Jobs 驱动路径、成功失败、取消拒绝、跨线程恢复和内联转移均保持原有语义 |
| V07 | CP06 | 真实 capture 中帧标记、区间、线程、曲线及消息可见，等级差异符合受控样例，断连后可退出 |
| V08 | CP06 | 常驻多模块共用 Client，宿主边界测量支持卸载后继续运行，无依赖已卸载代码的埋点 |
| V09 | CP02、CP06 | Emscripten NONE 可构建且能逐轮返回宿主，显式 TRACY 被拒绝。原生 Headless 无 GPU 或窗口依赖 |
| V10 | CP07、CP08 | 有五组可复核数据、限制和回退记录，说明真实覆盖和未覆盖项目 |

分别列 Windows、Linux、Emscripten 的实际覆盖。缺少某一平台时保留该行，不把 Linux 结果外推到 Windows。分别记录配置、构建、最终链接、实际运行与真实采集的证据。性能结果按[基准记录规范](../../benchmarks/results/README.md)区分显式资源与全局分配、采样与饱和吞吐。
