<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-007 Windows 与单线程 Web 阶段验收

Jobs 实现固定在 `25952a6c4bff7f29d881eab8d7564a50a4fddd06`，验收源码为 `a5a2e77611971527b928d5c324dd039d844e7382`。后一个提交只扩展[组件消费程序](../../tests/installed_package/components/jobs.cpp)，通过 `caors::jobs` 构造手动调度器、定向推进一个节点，并在当前线程同步执行同一张图。公共 API、对象布局与图接纳时序沿用 [JOB-006](2026-12-12-jobs-admission-consistency.md)。

## 验证边界

- [调度器回归](../../tests/jobs/scheduler)覆盖自动、手动、Inline、定向驱动，检查预算、执行权、取消、失败传播、回调和排空。原生线程的同步点和故障注入证据见 [JOB-006](2026-12-12-jobs-admission-consistency.md)。
- [Web 协议测试](../../tests/web/CMakeLists.txt)复用同一份驱动用例。单线程上 `wait()` 与 `help_until()` 返回 `forbidden`，宿主仍可通过有限次 pump 完成运行，再轮询协程所属执行器恢复等待方。[手动驱动用例](../../tests/jobs/scheduler/manual_drive_test.cpp)
- Linux 六组按本轮指定的平台范围留缺，包括 GCC、Clang 的静态及共享 Release，以及 Clang ASan、UBSan。恢复 Linux 验收时，在相同源码上按[仓库矩阵](../../.github/workflows/linux.yml)重建并运行。此缺口保留到 Linux 验收或发布范围决策；Windows/Web 的结果只能说明这两个平台。

## 主工程全量 CTest

| 配置 | 通过 / 注册 | 本机日志 |
| --- | ---: | --- |
| Windows x64 MSVC 共享 Debug | 132/132 | `debug.ctest.log` |
| Windows x64 MSVC 共享 Release | 132/132 | `windows-msvc-release.ctest.log` |
| Windows x64 MSVC 静态 Release | 125/125 | `windows-msvc-static-release.ctest.log` |
| Windows x64 clang-cl 共享 Release | 132/132 | `windows-clang-cl-release.ctest.log` |
| Windows x64 clang-cl 静态 Release | 125/125 | `windows-clang-cl-static-release.ctest.log` |
| wasm32 Emscripten 静态 Release，Node | 12/12 | `web.ctest.log` |

六组构建与 CTest 的退出码均为 0，共 658 次 CTest 执行通过。Windows 和单线程 Web 达到本阶段出口，可进入 JOB-008 性能测量。Linux 平台结果仍待补验。

## 安装消费与浏览器

安装包另行验证，使用新的消费端构建目录，在第二轮配置前将原安装目录整体移走。

| 消费环境 | 原前缀 | 迁移后前缀 | 覆盖 |
| --- | ---: | ---: | --- |
| Windows MSVC 共享 Release | 1/1 | 1/1 | 独立构建并运行 `caors.component.jobs`，CTest 使用导入目标指向的 DLL 目录。 |
| Web 静态 Release | 24/24 | 24/24 | 运行 Web 消费端全套 CTest，含 Jobs 组件。 |

Chrome 158.0.8127.108 的独立 smoke 也通过。作业的前驱、后继和协程恢复跨宿主事件循环执行，关闭后队列排空，跟踪的分配数与释放数相等。配置负例中，Emscripten 拒绝了共享库请求，也拒绝了在已成功配置的单线程目录内改用 `-pthread`。[浏览器用例](../../tests/web/browser_smoke.cpp)

## 在本机复验

Windows 使用 VS 2022 x64 开发环境及 MSVC 14.41 工具集，clang-cl 配置使用 LLVM 19。Web 使用 Emscripten 5.0.6。下例针对现有构建目录，每次先构建默认目标，再运行该配置注册的全量 CTest。命令退出码和测试日志保存在本机 `build/jobs-preflight/job-007/`。

```powershell
cmake --build build/job-000-vs --config Debug --parallel 2
if ($LASTEXITCODE) { throw 'Debug 构建失败' }
ctest --test-dir build/job-000-vs -C Debug --no-tests=error --output-on-failure --timeout 180
if ($LASTEXITCODE) { throw 'Debug 测试失败' }
foreach ($preset in 'windows-msvc-release','windows-msvc-static-release',
                    'windows-clang-cl-release','windows-clang-cl-static-release') {
  $dir = "build/jobs-preflight/$preset"
  cmake --build $dir --config Release --parallel 2
  if ($LASTEXITCODE) { throw "$preset 构建失败" }
  ctest --test-dir $dir -C Release --no-tests=error --output-on-failure --timeout 180
  if ($LASTEXITCODE) { throw "$preset 测试失败" }
}
# 在已加载 emsdk 的终端运行
cmake --build build/jobs-preflight/web --parallel 2
if ($LASTEXITCODE) { throw 'Web 构建失败' }
ctest --test-dir build/jobs-preflight/web --no-tests=error --output-on-failure --timeout 180
```

浏览器验证按[Web 工作流](../../.github/workflows/emscripten.yml)安装锁定的 Playwright 驱动，设置 `CHROME_PATH` 后执行 `node tests/web/browser_test.cjs build/jobs-preflight/web/tests/web`。同一工作流给出原前缀与迁移后消费端的独立配置、构建和测试命令。
