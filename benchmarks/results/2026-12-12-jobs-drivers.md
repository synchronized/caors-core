<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-008 静态图驱动成本

在同一台 Intel Core i5-8600K（6 个逻辑处理器）、Windows 10 专业版 x64 19045 上测量提交 `ba33d2ebe94e90d1b87d8ff0cf4d1824dc70bdf1`。基线为 JOB-007 的 `9309d9a9`。两次构建分别使用 `windows-msvc-static-release`（MSVC 19.41，/O2）和 `emscripten-static-release`（Emscripten 5.0.6，-O3，Node 24.19.0，单线程 wasm32）。变化限于基准和测量说明。Jobs 的公共 API、ABI、图接纳、运行所有权均沿用 [JOB-006](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/2026-12-12-jobs-admission-consistency.md)。

## 结果

复用图，每格为端到端 P50 / P99，单位 µs。先在每轮独立进程内按最近秩计算分位数，再取三轮对应分位数的中位数。[全部 210 行分轮结果（含均值、P95、重建、提交及分配）](2026-12-12-jobs-drivers.csv)

| 平台 | 64 节点负载 | 普通函数 | Inline | Manual | 自动驱动 |
| --- | --- | ---: | ---: | ---: | ---: |
| Windows | 长链 | 3.1 / 4.0 | 8.2 / 9.8 | 6.8 / 7.7 | 48.7 / 103.1 |
| Windows | 宽图 | 2.1 / 2.1 | 7.6 / 7.9 | 6.4 / 7.0 | 35.3 / 91.9 |
| Windows | 扇出与汇合 | 2.3 / 2.4 | 8.1 / 8.3 | 6.9 / 7.7 | 41.6 / 81.8 |
| Windows | 不规则依赖 | 2.2 / 2.4 | 8.2 / 8.6 | 7.0 / 7.8 | 44.7 / 66.0 |
| Windows | 混合负载 | 49.9 / 58.8 | 56.0 / 65.4 | 55.2 / 66.4 | 73.2 / 120.8 |
| Web | 长链 | 4.1 / 26.9 | 17.5 / 262.0 | 11.8 / 14.1 | 25.6 / 69.0 |
| Web | 宽图 | 2.9 / 5.2 | 11.2 / 15.1 | 11.5 / 13.1 | 15.0 / 25.4 |
| Web | 扇出与汇合 | 3.2 / 3.2 | 11.7 / 21.0 | 11.8 / 15.3 | 16.1 / 26.7 |
| Web | 不规则依赖 | 3.1 / 4.2 | 12.0 / 15.3 | 12.2 / 16.6 | 17.5 / 20.8 |
| Web | 混合负载 | 57.5 / 74.8 | 60.2 / 88.8 | 60.6 / 71.5 | 65.3 / 82.5 |

Windows 长链上，每次重建将 Manual 的 P50 从 6.8 提至 21.0 µs，其中构图 P50 为 14.1 µs，调用线程普通分配由 5 次升至 171 次。长链复用时，Inline 有 7 次普通分配，自动驱动有 32 次；二者的 P50 分别为 8.2、48.7 µs。宽图上的自动驱动也高于直接执行，这个规模尚未体现两个 worker 在端到端延迟上的收益。混合图提高了节点本身的计算成本，Windows 普通函数与 Manual 的 P50 分别为 49.9 和 55.2 µs。

Web 长链 Inline 的 P99 三轮分别为 301.4、262.0、203.0 µs，同轮 P50 为 17.5、17.1、18.2 µs。每轮均以新 Node 进程按相同顺序运行，未区分运行时预热、宿主调度等因素对尾部样本的贡献。该组数据适合保留作后续同条件复测，暂不能据此设定帧时间上限。

## 测量口径

- 五类负载各 64 个节点。长链逐个依赖前驱，宽图节点独立，扇出图有一个根、62 个分支和一个汇合点。不规则图按固定公式连接较早节点；混合图沿用相同依赖，将每八个节点中的一个从 32 轮整数计算提高到 4096 轮。
- 普通函数按拓扑序逐个调用。所有驱动共用节点函数，每个样本重置输出、交替使用两个输入种子，在计时外逐项核对 64 个结果。Manual 每次定向推进最多 8 个节点。自动调度每轮预算 8、每 Run 上限 2、固定 64 个续体席位；Windows 用两个 worker 并在提交线程等待，Web 通过 `manual_executor.poll_n(1)` 连续轮询。这里测量完成一张图的成本，不包含跨浏览器帧的等待时间。
- 所有驱动复用同一张已构建的图。三个 Jobs 模式另测每次重新建图。普通函数没有构图步骤。Inline 每次调用包含私有调度器的创建与回收；Manual 和自动调度器在测量前创建并复用。
- 每个组合先预热 32 次，再计时 256 次。每个平台启动三个独立进程，Windows 和 Web 依次运行。总耗时从调用前（重建时从构图前）到返回或成功观察终态，包含手动及自动句柄离开作用域，不含重新构建的图在该轮末尾的析构。自动调度在下一样本前确认已排空。提交耗时为整个 `submit` 调用，包含 Run 初始化；Windows 上也可能与 worker 工作重叠。Inline 不单列内部提交耗时。
- 每个组合另跑一次统计提交线程的普通标量 `operator new` 调用。CSV 的分配数来自该计数轮。其范围不含其他线程、对齐分配、PMR 独立后端和线程池初始化。Linux 延续 [JOB-007 的平台缺口](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/2026-12-12-jobs-platform-acceptance.md)。本轮未测多图并发、帧间间隔或系统饱和吞吐，未调整产品调度参数。

## 复现

启用 `CAORS_BUILD_BENCHMARKS=ON`，静态 Release 下构建 `caors_jobs_driver_benchmarks`。本次 Windows 在 VS 2022 x64 工具链中运行，Web 先加载 emsdk。每个进程在标准输出中给出逐样本 CSV；[汇总脚本](../execution/summarize_jobs.py)会检查每个组合的样本序号及数量。[实现](../execution/jobs_driver_bench.cpp) · [基准指南](../../docs/engineering/benchmarking.md)

```powershell
cmake --preset windows-msvc-static-release -B build/jobs-preflight/job-008/native -DCAORS_BUILD_BENCHMARKS=ON -DCAORS_BUILD_TESTING=OFF -DBUILD_TESTING=OFF -DCAORS_BUILD_EXAMPLES=OFF
cmake --build build/jobs-preflight/job-008/native --target caors_jobs_driver_benchmarks
emcmake cmake --preset emscripten-static-release -G Ninja -B build/jobs-preflight/job-008/web -DCAORS_BUILD_BENCHMARKS=ON -DCAORS_BUILD_TESTING=OFF -DBUILD_TESTING=OFF -DCAORS_BUILD_EXAMPLES=OFF
cmake --build build/jobs-preflight/job-008/web --target caors_jobs_driver_benchmarks
$dir = 'build/jobs-preflight/job-008'
foreach ($i in 1..3) {
  & "$dir/native/benchmarks/caors_jobs_driver_benchmarks.exe" > "$dir/windows-$i.csv"
  if ($LASTEXITCODE) { throw "Windows 第 $i 轮失败" }
  node "$dir/web/benchmarks/caors_jobs_driver_benchmarks.js" > "$dir/web-$i.csv"
  if ($LASTEXITCODE) { throw "Web 第 $i 轮失败" }
}
```

两端构建、六次执行及两次汇总均返回 0，共 53,760 个计时样本。本机原始样本归档为 `build/jobs-preflight/job-008/samples.zip`，SHA-256 为 `a355c82f18f1d1fc851a5cda4ab4492692f2599cb9f21bca8ebb4dc5651f6952`。本批可进入 JOB-009 文档与发布候选准备。
