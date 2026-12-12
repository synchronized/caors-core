<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-001 前置修复与 Windows、Web 验收

本记录承接 [JOB-000 审计](2026-12-09-jobs-source-audit.md)。测试对象为 `feature/jobs-foundation` 的 `1ad210c4` 加本轮工作区修复。配置日志、构建日志与完整 CTest 输出分别保存在主检出的 `build/jobs-preflight/`；复现栈在 `build/job-000-vs/trace.log`。本轮先恢复已有套件，再开始 [v0.11.0](../versions/v0.11.0.md) 的 JOB-001。

## 故障从哪里发生

原用例 `tests/execution/thread_pool/thread_pool_test.cpp:199–215` 逐次使用户提供的 PMR 资源分配失败，要求线程池构造抛出 `std::bad_alloc`，并归还之前取得的字节。Windows x64、MSVC 19.41、Debug 的单用例进程原先返回 3。本轮使用相同线程池容量与故障序列，在独立探针中记录实际抛出位置与 terminate 调用栈。

第六次分配请求 16 字节。路径是 `thread_pool::thread_pool → thread_pool::impl → bounded_queue::bounded_queue → std::pmr::forward_list 的 allocator 构造 → _Alloc_proxy → memory_resource::allocate`。MSVC STL 14.41 的调试迭代器通过该资源创建容器代理，而其仅接收 allocator 的 forward_list 构造函数标记为 noexcept。异常在容器构造处触发 terminate，外层池没有机会回滚并把异常交给调用者。

修复位于 [bounded_queue 构造函数](../../src/caors/execution/bounded_queue.cpp)。用于存放增量续体块的链表改用元素计数为零且显式传入同一 allocator 的构造重载。它仍从空链表开始，每个实际块仍由原资源在扩容时分配；调试代理的分配失败现在可以正常展开。原故障注入用例保持原来的逐次失败与字节回收断言。

## 定点复验

从同一 VS Debug 目录重新构建 `caors_execution_thread_pool_test`，用原随机种子 `1131610602` 单独运行 `[pool.allocation]`，18 个断言通过，退出码 0。独立探针的第六次故障按预期被调用方捕获，继续经过第七、第八次注入并正常结束。

首次全量 Windows Debug 在上述修复后通过 130/132 项，另有两个原有用例在注入分配失败时异常退出。

| CTest | 触发条件 | 修复位置 |
| --- | --- | --- |
| `caors.integration.memory_containers` | 输出资源拒绝分配时，刷新应抛出 `bad_alloc`，上一次快照应保持可读。[用例](../../tests/integration/memory_containers/memory_containers_test.cpp) | [快照](../../include/caors/integration/memory_containers.h)及[刷新临时缓冲](../../src/caors/integration/memory_containers.cpp)使用原输出资源构造零长度向量。 |
| `caors.meta.builder` | 默认参数匹配使用耗尽的临时资源时，位置和具名参数入口均应传播 `bad_alloc`；之后可用正常资源重试。[用例](../../tests/meta/builder/builder_test.cpp) | [参数匹配与调用帧](../../src/caors/meta/detail/method_data.cpp)和[转换参数准备](../../include/caors/meta/detail/call/match_arguments.h)使用可传播分配异常的零长度向量构造重载。 |

两项在修复后的同一 VS Debug 构建中用种子 `1131610602` 独立复验：内存快照 4 个用例、该次运行 130 个断言，反射构建器 15 个用例、259 个断言，进程均返回 0。快照套件包含并发采样，其断言数会随采样变化。

**为什么写 `vector(0, alloc)`。** `0` 表示初始元素数。两种重载在成功时都构造空向量；本机 MSVC STL 14.41 的 `include/vector:605–615` 中，`vector(alloc)` 声明为 `noexcept`，而 `vector(count, alloc)` 允许抛出。两条路径在 Debug 下都可能为迭代器代理申请内存。传零的目的是选中允许失败的构造函数，使调用方能处理资源耗尽。队列里的 `forward_list` 对应同一工具集的 `include/forward_list:548–553,575–578`。

## 矩阵范围

取[仓库 CI 策略](../guides/ci.md)中 Windows 的 MSVC 与 clang-cl 各自静态、共享四个 Release 组合，以及 Emscripten 单线程 Release，补充复现本次缺陷的 Windows VS Debug 共享构建。每组构建全部默认目标，执行该配置注册的全部 CTest，保留失败输出。Linux 的 GCC/Clang 静态与共享 Release、Clang ASan 和 UBSan 六组按本次委托排除，留在 JOB-007 跨平台门槛中。浏览器独立 smoke、压力工作流和性能测量不计入本次 CTest 数量。

| 配置 | CTest 通过 / 总数 | 本机日志（相对 `build/jobs-preflight/`） |
| --- | ---: | --- |
| Windows MSVC 共享 Debug（缺陷复现配置） | 132/132 | `debug-after.ctest.log` |
| Windows MSVC 共享 Release | 132/132 | `windows-msvc-release.after.ctest.log` |
| Windows clang-cl 共享 Release | 132/132 | `windows-clang-cl-release.ctest.log` |
| Windows MSVC 静态 Release | 124/124 | `windows-msvc-static-release.ctest.log` |
| Windows clang-cl 静态 Release | 124/124 | `windows-clang-cl-static-release.ctest.log` |
| Web wasm32 静态 Release，Node | 11/11 | `web-after.ctest.log` |
| Web 安装消费端，原前缀 | 24/24 | `web-consumer-original.ctest.log` |
| Web 安装消费端，移走原前缀后重新配置构建 | 24/24 | `web-consumer-relocated.ctest.log` |

**可以进入 JOB-001。** 同一配置的重复运行只计最终一次。Windows 五组共 644 项，Web 主套件 11 项，两次安装消费各 24 项，共 703 次 CTest 执行全部通过。每行按该配置注册的测试总数计算。六组 Linux 仍待 JOB-007 补验；本轮也未验收 Manual、Inline 或其他待实现的驱动能力。

### 在本机复跑

Windows 使用 VS 2022 x64 开发环境、14.41 工具集，clang-cl 使用 LLVM 19.1.7。以下命令针对本次保留的构建目录；首次配置其他机器见[构建指南](../guides/build.md)和 [Web 工具链指南](../guides/emscripten.md)。

```powershell
cmake --build build/job-000-vs --config Debug
ctest --test-dir build/job-000-vs -C Debug --no-tests=error --output-on-failure --timeout 180

foreach ($preset in 'windows-msvc-release', 'windows-clang-cl-release',
                    'windows-msvc-static-release', 'windows-clang-cl-static-release') {
  $dir = "build/jobs-preflight/$preset"
  cmake --build $dir --config Release
  if ($LASTEXITCODE) { throw "$preset 构建失败" }
  ctest --test-dir $dir -C Release --no-tests=error --output-on-failure --timeout 180
  if ($LASTEXITCODE) { throw "$preset 测试失败" }
}

# 在已加载 emsdk_env.ps1 的终端运行
cmake --build build/jobs-preflight/web
ctest --test-dir build/jobs-preflight/web --no-tests=error --output-on-failure --timeout 180
```
