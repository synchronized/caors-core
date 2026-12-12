<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-006 接纳回滚与运行一致性

基线为 `feature/jobs-foundation` 的 `8c56c2b3`。本批修复接纳期间图句柄被替换和 MSVC Debug 迭代器代理分配失败两条路径，公共 API 和对象布局保持兼容。

## 契约与证据

| 契约 | 实现与验证 |
| --- | --- |
| CJ128 执行权 | `submit` 在入口持有原图，预留续体后仍对同一对象执行 `busy.exchange(true)`。预留回调替换句柄时，独立提交原图得到 Busy，替换后的图可执行。既有用例验证完成回调重提后，消费旧投递不影响新 Run。[实现](../../src/caors/jobs/scheduler.cpp) · [回归测试](../../tests/jobs/scheduler/baseline_test.cpp) |
| CJ129–130 终态、交付、回收 | 旧 Run 在锁外释放工作区和图捕获，保留历史句柄可观察终态。回调在途或旧轮次仍排队时，调度器继续报告尚未排空。复跑了含重入析构、晚登记和并发取消的原生套件。[测试](../../tests/jobs/scheduler/baseline_test.cpp) |
| CJ131 接纳失败 | 针对两节点依赖图，从第一次普通标准分配开始逐次注入单次失败。每次异常后检查普通分配存活块数恢复、没有节点运行、队列无投递、调度器排空，然后在原调度器重提同一张图并运行到成功。自动模式的队列恰有两个所需席位。原生 MSVC Debug 在修复前因第 8 次分配失败触发 terminate。Run 工作区的空向量改用长度构造后，调试代理分配失败可正常展开。现有 PMR 续体扩容用例另外覆盖错误码路径。[独立测试](../../tests/jobs/admission/allocation_test.cpp) · [续体测试](../../tests/jobs/scheduler/scheduler_test.cpp) |
| CJ132–133 子图与关闭 | 顶层 Close 与接纳交错、已接纳图继续完成均由现有套件验证。Joined Subgraph 的接纳、取消和发布属于阶段 D，届时验证。 |
| CJ134–135 终态优先级与可见性 | 原生用例用同步点固定取消时仍有失败节点在途，验证最终 Failed。两个 worker 的前驱写入对合并节点可见。新增用例由宿主线程等待手动 Run，在线程 join 之前读取普通整数，验证终态观察路径。[原生用例](../../tests/jobs/scheduler/scheduler_test.cpp) · [观察者测试](../../tests/jobs/scheduler/baseline_test.cpp) |

## 本机复验

以下为修复后的结果，构建与 CTest 退出码均为 0。

| 环境 | 结果 |
| --- | --- |
| Windows MSVC 共享 Debug | 调度器套件连续通过 25 次。CTest 为测试进程将 CAORS DLL 的实际产物目录加入 PATH。 |
| Windows MSVC 静态 Debug / Release | 独立故障注入测试均通过。手动 / 自动提交的普通分配点分别为 Debug 10 / 22，Release 6 / 13。 |
| Windows Clang ASan RelWithDebInfo | 调度器套件连续通过 5 次，分配测试通过 1 次。首次启动调度器测试返回 0xc0000139；将编译器配套的 ASan 运行库目录置于 PATH 首位后通过。 |
| 单线程 Web Release | 协议与分配测试通过 2/2。手动 / 自动提交分别覆盖 6 / 13 个普通分配点。 |

以下命令使用现有构建目录。Windows Ninja 在 VS x64 工具链环境运行，Web 先加载 emsdk。ASan 的 `clang++` 取自该构建的 CMake 缓存。

```powershell
cmake --build build/job-000-vs --config Debug --target caors_jobs_scheduler_test --parallel 3
ctest --test-dir build/job-000-vs -C Debug -R '^caors\.jobs\.scheduler$' --repeat until-fail:25 --timeout 90 --output-on-failure
foreach ($dir in 'build/windows-msvc-static-debug', 'build/jobs-preflight/windows-msvc-static-release') {
  cmake --build $dir --target caors_jobs_admission_test --parallel 3
  ctest --test-dir $dir -R '^caors\.jobs\.admission$' -V
}
cmake --build build/m07-async-jobs-asan --target caors_jobs_scheduler_test caors_jobs_admission_test --parallel 3
$asanDir = Join-Path (& clang++ -print-resource-dir) 'lib/windows'
$env:PATH = "$asanDir;$env:PATH"
ctest --test-dir build/m07-async-jobs-asan -R '^caors\.jobs\.scheduler$' --repeat until-fail:5 --timeout 90 --output-on-failure
ctest --test-dir build/m07-async-jobs-asan -R '^caors\.jobs\.admission$' --output-on-failure
cmake --build build/jobs-preflight/web --target caors_web_protocol_test caors_jobs_admission_test --parallel 3
ctest --test-dir build/jobs-preflight/web -R '^caors\.(web\.protocol|jobs\.admission)$' -V
```

独立注入目标只用于静态链接宿主，避免替换其他测试或共享库的分配器。无异常配置返回 CTest 的跳过状态，本轮验证的是启用异常的构建。平台范围限 Windows 和 Web，Linux 六组留缺；UBSan、TSan 和开放的后续子图契约均未验证。可进入 JOB-007。
