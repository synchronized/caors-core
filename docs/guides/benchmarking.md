<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Benchmarking

CAORS 使用 `ctrack` 作为轻量 benchmark / profiling 工具，按需从锁定源码缓存创建
`ctrack::ctrack` interface 目标；不构建其上游示例、测试和 benchmark。获取、版本复用及离线准备
见[第三方依赖指南](third-party-dependencies.md)。

源码分组和目标入口见[基准目录](../../benchmarks/README.md)，历史数据与记录格式见
[结果索引](../../benchmarks/results/README.md)。本页统一维护构建、用例和统计范围。

## 构建和运行

静态 Release 构建提供 `caors_jobs_driver_benchmarks`，比较普通函数、Inline、手动推进和执行器驱动。Windows 的执行器使用两个 worker，单线程 Web 由 Node 宿主轮询队列。五种图各用 64 个节点，每个组合先预热 32 次，再记录 256 个样本，并单独执行一次分配计数。每一轮检查全部节点输出。开启 `CAORS_BUILD_BENCHMARKS` 后构建该目标，直接运行原生程序或用 Node 运行生成的 JS，将标准输出重定向到 CSV。每个平台单独执行三次，再汇总各轮的均值、分位数、构图和提交耗时以及调用线程的分配次数。

```powershell
python benchmarks/execution/summarize_jobs.py windows native-1.csv native-2.csv native-3.csv > windows-summary.csv
python benchmarks/execution/summarize_jobs.py web web-1.csv web-2.csv web-3.csv > web-summary.csv
```

原生平台可构建 `caors_foundation_benchmarks`，直接启动可执行文件，测量不可变 Value 的共享复制、叶节点补丁与差异，以及同一静态作业图在 1、2、4 个 worker 上的吞吐与提交到完成的 P95、P99 延迟。初版五轮样本和输入规模见[版本性能对照](../../benchmarks/results/2026-12-06-windows-msvc-foundation-release.md)。

原生平台同时启用 `CAORS_BUILD_TESTING` 和 `CAORS_BUILD_BENCHMARKS` 时可构建
`caors_identity_probe_benchmark`。从构建目录的 `tests/core/native_identity_boundary/`
运行该程序，输出类型数、单次登记与查询的平均纳秒数。输入和测量范围见
[P01 基线](../../benchmarks/results/2026-11-30-windows-msvc-native-identity.md)。

benchmark 默认关闭，避免影响普通开发构建：

```sh
cmake --preset windows-clang-static-debug -DCAORS_BUILD_BENCHMARKS=ON
cmake --build --preset windows-clang-static-debug --target caors_benchmarks
build/benchmarks/caors_benchmarks 100000
```

命令行参数是每个用例内部循环次数；不传时默认 `100000`。

Debug benchmark 只适合确认用例能运行、观察 API 相对路径和粗略热点，不适合作为真实性能结论。
正式比较提交之间的性能时使用 Release preset，并固定迭代次数：

```sh
cmake --preset windows-clang-benchmark
cmake --build --preset windows-clang-benchmark --target caors_benchmarks
build/windows-clang-benchmark/benchmarks/caors_benchmarks 100000
```

Linux 下使用对应 release preset：

```sh
cmake --preset linux-clang-benchmark
cmake --build --preset linux-clang-benchmark --target caors_benchmarks
build/linux-clang-benchmark/benchmarks/caors_benchmarks 100000
```

建议同一机器、同一构建目录、同一迭代次数至少运行 3 次，取中位数对比。运行前尽量关闭无关后台任务；
如果要比较不同 API 路径，优先看同一次运行内的相对差异。如果要比较不同提交，记录编译器、preset、
迭代次数和提交号。

人工整理后的 release benchmark 历史摘要放在 `benchmarks/results/`。该目录只提交摘要，不提交完整
`ctrack` 原始控制台输出。

当前 registry 查询快路径的 release 摘要见
`benchmarks/results/2026-07-27-windows-clang-benchmark-7015a59.md`。

Meta wrapper 的布局与注册分配样本随普通 benchmark 输出。每个样本向独立 registry 注入跟踪资源，输出空 registry 的基线、注册增量和销毁后的存活字节。序列化样本按下方列出的输出、结果或临时资源统计。历史样本的统计范围可能不同，比较时须核对资源来源。

## 独立调度器目标

```sh
cmake --preset windows-clang-benchmark
cmake --build --preset windows-clang-benchmark --target caors_scheduler_benchmarks
build/windows-clang-benchmark/benchmarks/caors_scheduler_benchmarks
```

### 调度器与续体

直接运行 `caors_scheduler_benchmarks`，每个场景采集 10,000 个样本，输出 P50、P95、吞吐和
显式资源分配。`manual.lifecycle` 包含构造和销毁，`manual.post_poll` 与其 `.trace` 变体
对比常驻队列关闭和开启追踪的成本。`pool.roundtrip` 包含单 worker 的屏障任务和线程同步。
分配统计仅覆盖显式传入的资源。

运行 `caors_scheduler_benchmarks --continuations` 可对比普通队列已满时交付 64 个回调的成本。
各组先预热 100 轮，再采集 5,000 轮。每轮开始前向容量为 1 的普通队列投递一个标记任务。

| 输出 | 方法 | 需要注意 |
| --- | --- | --- |
| `grow` | 原执行器按需扩展续体席位 | 复用已经分配的席位 |
| `grow.first` | 每轮新建执行器，首次预约 | 包含首次扩容，构造和销毁在计时外 |
| `fixed` | 预置 64 个固定席位 | 容量成本计入初始化 |
| `host_drain` | 队满时由宿主轮询再重试 | 提交期间会执行其他工作 |
| `channel` | 另建容量为 64 的队列 | 宿主需额外推进该队列 |

输出每批交付与排空（delivery）、总耗时（total）的 P50 和 P99，单位为纳秒。
使用续体许可的组另报预约耗时（admit）。总耗时按每轮独立计量，不能将分位数相加。
单独用跟踪资源统计初始化、首次预约、交付及复用时的分配，检查销毁后活动字节归零。
这是单线程手动执行器对照，未测量跨线程唤醒、真实 I/O 或完整协程的开销。

## 当前用例

当前 `caors_benchmarks` 覆盖以下稳定热路径：

- `caors::string_name`：热路径 intern 查找和轻量比较。
- `meta::resolve<T>()` / `registry.find_type<T>()`：运行期类型查询。
- Registry 查询对比可写注册表的加锁查询与冻结后的类型、属性、方法和记录元数据查询。
- `meta.registry.frozen_*_lookup` 测本地属性和方法命中。`property_` 和 `method_` 后接
  `local_miss`、`inherited_hit`、`inherited_miss` 对照本地未命中和单继承查询。
  名称预先驻留，基类各含一个属性和方法，派生类无本地声明。结果不代表大型继承图。
- Registry 资源基准使用相同的注册类型，测量 system、monotonic 和 pool 的注册、查询和销毁。`meta.registry.resource.<system|monotonic|pool>.<register|query|destroy>` 输出对应阶段耗时。`destroyed` 记录 Registry 析构后池或单调资源保留的内存，`released` 记录资源释放后的余额。
- `meta::property` / `meta::any_ref`：成员属性、readonly 属性和 getter/setter 属性的 typed、
  `value`、`any`、compiled accessor 与直接成员访问路径。返回值 getter 使用装箱路径，返回引用的
  accessor 才参与 typed 原地读写。
- `meta::method` / `meta::overload_set::invoke()`：直接 C++ 调用、const/non-const member、
  `invoke()`、`call()`、`call_any()`、精确重载、默认参数和安全数值转换的
  对比。
- `meta::property` / `meta::overload_set` 缓存句柄与 `instance` 按名便利入口的对比。按名入口每次
  调用都会查询属性或方法，热点循环应缓存 property / method 视图。
- Meta wrapper 样本：输出 property/method wrapper、record 和公共句柄的尺寸与对齐；诊断构建还会
  输出 32 个混合 property 或 method 类型注册时的净分配次数、字节数和销毁后存活内存。
- `meta::any_ref` / `meta::any`：运行期引用创建、类型检查和标量装箱。
- `small_vector` 内联/溢出路径，以及系统资源、fixed pool、size class pool 与标准 PMR pool 的混合尺寸分配。
- tasks coroutine：请求已完成、单等待者和四等待者的显式资源分配及 p50/p95。

冻结属性的四组样本对同一个可写整数成员执行相同的读写。`frozen_bind` 每次调用
`property.bind(host).try_borrow()`，`frozen_bound` 复用同一宿主的逻辑位置；
`frozen_get_ref` 使用类型化宿主直接借用，`frozen_compiled` 将属性声明类的子对象地址传给已编译的
`property_accessor`。常规反射和序列化 Plan 使用 `property.bind(host)` 校验宿主及继承路径。
已知宿主类型且需要反复借用时可以缓存 accessor，调用方负责地址调整和生命周期。[本机测量结果](../../benchmarks/results/2026-12-05-windows-msvc-property-borrow.md)

- `math`：`vec3` 点积/叉积/归一化、`mat4` 乘法、`mat4 * vec4`、四元数旋转、TRS 构造、
  透视投影矩阵构造、frustum 粗略裁剪和 project/unproject。
- math 动态路径：`math.meta.property_vec3_typed/value/any`、`math.meta.property_mat4_typed`、
  `math.meta.method_vec3_direct/value/any`、`math.meta.any_ref_vec3`、`math.meta.any_vec3` 和
  `math.meta.any_quat`。这些用例用于观察数学类型经过 `meta::property`、`meta::method`、
  `any` 和 `any_ref` 时的额外成本，并与直接 C++ 调用对比。
- 序列化基准在计时前冻结角色类型的计划并导出契约。准备阶段校验同一角色的原生采集、普通 JSON 解析和 MessagePack 解析均得到相同的具名记录。
- `plan_capture` 和 `manual_core_record` 分别测计划采集和直接构造记录。`plan_find`、`plan_schema_property_lookup`、`properties_get_ref` 和 `field_refs_to_core_value` 拆分计划查询、按契约字段查属性、借用字段以及从已知标量构造值的成本。
- `schema_decode_json`、`schema_decode_messagepack` 测按离线契约解析为 `caors::value`。`plan_restore_json_value` 和 `plan_restore_messagepack_value` 从预解析值恢复对象。`plan_read_json` 和 `plan_read_messagepack` 包括格式读取与对象恢复。
- JSON 写出包含直接驱动 writer、计划写入复用缓冲区、计划返回新字符串和从预构造记录按契约编码。带 `plan_`、`schema_` 的新样本与历史旧 DOM 样本使用不同的计时名称。

## 分配统计

`caors_benchmarks` 在时间统计之外会额外打印 `Allocation samples`。这些样本使用
`tracking_resource` 记录分配次数、分配字节、峰值和退出样本后的 live 字节数，用来辅助判断：

- `serialization.plan_capture.scratch` 和 `serialization.plan_read_json.scratch` 仅统计传给执行选项的临时资源。不可变值的独立存储不计入该数字。
- `serialization.plan_write_json_reused_buffer.output_and_scratch` 汇总输出缓冲、writer 与计划向跟踪资源申请的内存。
- `serialization.plan_read_messagepack.result` 记录显式结果资源的分配。`temporary_upstream` 和 `temporary_logical` 分别记录临时栈的上游分配和逻辑峰值。每次读取由样本建立作用域并回退临时栈。

分配统计不是耗时 benchmark。它用于发现分配热点和泄漏风险，正式性能对比仍以 Release benchmark
同机重复运行结果为准。

registry 资源策略同样属于相对测量。注册和卸载每种策略只执行一次，查询次数才由命令行迭代参数控制；
因此正式判断应至少运行三轮，并结合分配次数、峰值、销毁后的保留量与实际 Registry 生命周期，
不能根据一次冒烟结果直接替换默认资源。

## Math Fast Path 判断

math benchmark 分成两类：

- 纯计算微基准：`math.vec3.dot_cross_normalize`、`math.mat4.multiply`、`math.dmat4.multiply`、
  `math.mat4.transform_vec4`、`math.quat.rotate`、`math.trs`、`math.perspective_rh_zo`、
  `math.frustum_cull` 和 `math.project_unproject`。这些用例判断数学实现本身的标量成本，
  例如矩阵乘法、四元数旋转和投影 helper 是否需要手动展开、SIMD 或 affine 快路径。
- 动态访问微基准：`math.meta.*` 用例判断数学类型经过 `any`、`any_ref`、
  反射属性和反射方法时的额外成本。这些数据记录原生调用与反射调用的差距。

当前数学值的存储契约见[math 参考](../reference/math.md#meta-注册和序列化)，
候选范围与启动条件统一见[路线图](../roadmap.md#研究与复验)。


## 后续适合拆分的专项

- IO 系统：本地文件系统、挂载路径解析、字节流读写和大文件/小文件混合负载。
- 对象系统：`object_id` 生成、对象注册、handle/ref 查询和对象工厂。
- 序列化文本后端：JSON 文本读写、调用方提供 buffer、不同 field policy。
- 内存系统：`caors::resource`、分配器、策略资源和 debug tracking。

资源、IO 和异步任务受外部环境、线程调度、缓存状态影响更大，建议保持独立目标和独立输入数据。

## 约定

- benchmark 源码放在 `benchmarks/`，目标名使用 `caors_<topic>_benchmarks` 或
  当前聚合目标 `caors_benchmarks`。
- 聚合 benchmark 的源码按主题拆分到 `benchmarks/core`、`benchmarks/meta`、
  `benchmarks/math`、`benchmarks/serialization`、`benchmarks/memory` 等目录；
  跨主题 fixture、测试数据和公共辅助函数放在 `benchmarks/support`。
- benchmark 目标只在 `CAORS_BUILD_BENCHMARKS=ON` 时加入构建。
- 用例应优先测公开 API。普通动态调用覆盖 `invoke()` 和 capability facade；
  只有在比较精确 C++ 语义或高级扩展成本时才单独测 `any`、`call_any()` 或 raw ops。
- 每个用例应使用固定输入，避免把日志、文件系统、网络或随机数据成本混入基础 API 测量。


资源与来源快照基准已移除，旧测量只保留在历史结果中。

### Jobs 扩展对照

静态构建的 `caors_jobs_driver_benchmarks --extensions` 输出原始 CSV。固定同一负载比较每帧重建和复用 Binding、不同 grain 的静态分块与 Joined 子图、一次性和持续 Driver 的长链。计时与调用线程普通分配数分轮测量。Lane 混合负载分别记录两类任务的入队到开始时间、总耗时和各工作项运行时间之和，可由此计算排队 P95/P99、吞吐及 worker 利用率。单线程 Web 用 Node 执行同一目标生成的 JavaScript。
