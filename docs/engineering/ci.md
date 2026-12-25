<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CI 与验证策略

本页维护当前工作流职责、触发方式和按改动选择检查的规则；具体构建命令见
[构建指南](../guides/build.md)，开发顺序见[开发规范](development.md)，发布门槛见[发布清单](checklists/release-readiness.md)。
工作流 YAML 是实际触发和矩阵的实现来源，历史通过记录不能替代当前发布提交的验证。

## 当前工具能力

| 入口 | 触发 | 实际覆盖 |
| --- | --- | --- |
| [CI](../../.github/workflows/ci.yml) | 手动，或每周一北京时间 02:00 | 统一选择快速、常规或发布验收范围，每周只调度常规矩阵 |
| [Linux](../../.github/workflows/linux.yml) | 手动或由 CI 调用 | 下列 6 组；普通 Release 验证安装迁移，动态 Release 审计符号与依赖 |
| Tracy 专项 | 手动运行 Linux 的 `full` 或 `profiling` | 静态 DETAILED、动态 BASIC 安装迁移和真实采集，Web 工作流单独检查拒绝开启 |
| [Windows](../../.github/workflows/windows.yml) | 手动或由 CI 调用 | 下列 4 组，均验证安装与迁移 consumer |
| [Emscripten](../../.github/workflows/emscripten.yml) | 手动或由 CI 调用 | 单组静态 Release：完整库、公共头、Node 协议测试、浏览器与安装迁移 consumer |
| [Linux Stress](../../.github/workflows/linux-stress.yml) | 手动或由 CI 调用 | Clang Shared ASan 检查卸载、任务、内存及 MessagePack；Clang TSan 检查 Execution、Async、Jobs 和 Diagnostics 的并发契约 |
| [MSVC 包装脚本](../../scripts/msvc.ps1) | 本地调用 | 初始化 Visual Studio 环境，按 preset 配置、构建与测试 |
| [安装包验证](../../cmake/caors_verify_installed_package.cmake) | 本地、Linux 和 Windows 工作流调用 | 在原前缀和迁移后的前缀分别运行[消费测试](../guides/build.md#安装验证脚本) |

统一入口按范围调用平台工作流，平台工作流负责矩阵和验收步骤，[caors-ci](https://github.com/synchronized/caors-ci) 负责准备编译器与 SDK，[项目 Action](../../.github/actions/setup-dependencies) 负责依赖缓存。单一平台或预设可直接调用对应工作流。

- 手动默认的 `quick` 运行 Linux Clang 动态、Windows clang-cl 动态和 Web 静态 Release。Windows 快速检查使用预装工具链，涉及 cl.exe 或 MSVC 专项探针时另选 MSVC 预设或 `full`。
- `full` 覆盖 6 组 Linux、4 组 Windows 和 Web。手动运行时还包含两组 Tracy，每周定时运行不含 Tracy。
- `release` 在手动 `full` 基础上增加无异常与链接契约、Android 和两项 Linux Stress，共 17 个作业。此入口仅验收，不打标签或发布制品。

文档与公开发布均不另设工作流。Tag、Release 和发布准备 PR 不触发矩阵。
普通分支 push、PR 更新及 main push 不自动运行 Linux/Windows CI；本页不引入新的自动触发。
无异常公共头探针不等于完整无异常运行矩阵，ASan 不等于 UBSan，consumer 检查不等于成品 SDK 发布。

## 工具链兼容性实验

[实验工作流](../../.github/workflows/compatibility.yml)仅按授权手动触发，不参与每周任务和发布验收。工作流文件需已进入默认分支。实验版本和平台组合由 [矩阵脚本](../../scripts/compatibility.py)维护。默认选择全部静态组合，`compiler` 可取 `msvc`、`clang-cl`、`gcc`、`clang`、`emscripten` 或 `all`。可选的 `version` 精确匹配矩阵标签。

```sh
gh workflow run compatibility.yml --ref <branch> -f compiler=clang
gh workflow run compatibility.yml --ref <branch> -f experiment=shared
gh workflow run compatibility.yml --ref <branch> -f experiment=performance
gh workflow run compatibility.yml --ref <branch> -f experiment=transfer
gh workflow run compatibility.yml --ref <branch> -f compiler=msvc -f version=14.44
```

兼容性和缓存实验均使用 Release。`static` 是静态全量矩阵，`shared` 覆盖最低候选和日常候选的动态库组合，Web 只支持静态。两者都验证安装与迁移。

`performance` 在 Windows 上对 MSVC 和 clang-cl 的日常候选比较静态构建。每种编译器各跑一组 `-j2`、一组 `-j4` 和一组 `-j4` 加 sccache。缓存组校验固定版本下载摘要，首次构建后清理 Ninja 输出、重置统计并在同一台机器重新编译，随后运行测试。此模式不做安装验收。比较构建步骤耗时和实际缓存命中数；热缓存不包含跨 Runner 的缓存传输成本，单次结果不能证明稳定提速。

`transfer` 用相同的 Windows 缓存配置，每个作业只构建一次。首次成功后用 `gh run rerun <运行ID>` 在新 Runner 上复测同一提交。缓存键包含编译器、版本和 SHA，先核实首次未命中且成功保存，再比较恢复时间、编译命中率和整个作业耗时。该实验不衡量不同提交间的增量收益。

跨提交实验使用 Windows MSVC 14.41 和 clang-cl 20.1.8，静态 Release，编译并行度 4。选择已审查、包含相同环境 Action 和兼容性脚本入口的祖先提交。计划阶段检查祖先关系，并要求两端的 CMakePresets.json、依赖准备 Action、自举脚本和依赖清单相同。两次运行必须使用同一分支、同一目标 SHA 和同一基线完整 SHA。

```sh
gh workflow run compatibility.yml --ref <branch> -f experiment=incremental -f baseline=<基线完整SHA>
# 等待 seed 测试通过且缓存成功保存，从运行地址或摘要取得数字 ID
gh workflow run compatibility.yml --ref <branch> -f experiment=reuse -f baseline=<基线完整SHA> -f seed_run=<预热运行ID>
```

- `incremental` 的 `seed` 作业检出基线，使用空 sccache 构建并测试。工作流显示的 SHA 属于目标提交，实际构建的基线 SHA 见作业摘要。`j4` 作业直接构建目标提交，不启用编译缓存。
- `reuse` 在新 Runner 上构建目标提交，按预热运行 ID、工具集、编译器版本和提交对精确恢复缓存，找不到缓存时失败。只读使用缓存，不回写基线。独立采样时重新发起 incremental，重跑同一运行会复用运行 ID。
- 比较同一目标的 `j4` 与 `reuse`，分别记录编译时间、作业总耗时和命中数。单独记录 `seed` 的成本，不能将不同源码的构建耗时直接视为增量收益。各组均执行测试，不验证安装。

核对运行 SHA、镜像版本、编译器和标准库，按 Job 摘要和日志区分环境准备、C++20 探针、配置、构建、运行测试、安装及迁移消费。未能准备环境的组合没有兼容性结论；探针会实际实例化 Meta 所需的 `iota_view` 和 `transform_view`，通过后仍需运行协程等测试。不同平台、标准库和缓存状态的耗时不能直接归因于编译器版本。支持起点见[构建指南](../guides/build.md#环境要求)。

原生 setup Action 先探测本机，`version` 按数字段前缀选择，`minimum-version` 设最低要求。默认禁止安装，显式启用 `install-if-missing` 后才尝试获取缺失工具集。Windows 的 clang-cl 复用先前初始化的 MSVC STL 和 SDK。Linux 优先用系统包，Ubuntu 24.04 缺少 Clang 包时按需使用 [LLVM 官方签名源](https://apt.llvm.org/)。Web 使用 Linux 宿主和指定版本 emsdk。依赖缓存只复用第三方归档和源码，不共享编译结果。

在已初始化的原生工具链和 Ninja 环境中，用 `python -B scripts/test_compiler_checks.py` 验证配置缓存、交叉运行和失败诊断。MSVC 的帧释放和 GCC 的首次恢复检测见[构建指南](../guides/build.md#环境要求)。

本地用 `python -B scripts/test_compatibility.py` 检查矩阵和版本选择，用 `actionlint` 检查工作流。

## 常规矩阵

Linux 的 GCC 组合用 Debian 13 的 GCC 14，启用 `contracts` 时用 GCC 12.4 运行 GCC 矩阵，独立的无异常契约作业使用 GCC 14，Clang 组合用 Debian 12 的 Clang 19 与 libstdc++ 12。常规配置为
`linux-clang-release`、`linux-gcc-release`、`linux-clang-static-release`、`linux-gcc-static-release`、`linux-clang-asan`、`linux-clang-ubsan`。
Windows 的 cl 固定 MSVC 14.41，clang-cl 使用 LLVM 20.1.8 与 MSVC 14.44 STL。优先使用预装工具链，缺失时安装对应版本。编译并行度为 4。常规配置为
`windows-msvc-release`、`windows-msvc-static-release`、`windows-clang-cl-release`、`windows-clang-cl-static-release`。
Emscripten 另设一组 `emscripten-static-release`，使用固定工具链；操作与平台边界见 [Web 指南](../guides/emscripten.md)。
没有 static 的名称均为动态库。ASan 与 UBSan 保持独立 Debug 配置，分别检查内存和未定义行为。
普通 Release 覆盖两种编译器与两种链接方式。

Debug、Windows 的 clang++ 驱动和 Visual Studio generator presets 可在本地按需验证。
涉及调试宏、调试 CRT、断言或特定编译器问题时补相应组合。

## 按改动选择检查

| 改动 | 最低相关验证 | 扩大验证的条件 |
| --- | --- | --- |
| 纯 Markdown | 文件链接、锚点、分类可达性、命名、UTF-8/LF、`git diff --check` | 改了操作命令时核对实际脚本/目标；不触发完整 Linux CI |
| 共享规范与工程脚本 | 规范 check、verify、diff，相关脚本测试和文档检查 | 修改工作流时跑 actionlint；改变构建行为时按受影响平台验证 |
| 局部实现或缺陷 | 相关构建与行为测试，必要时补失败路径 | 跨模块影响或本地无法覆盖的平台进入 Linux CI |
| 普通功能或公共 API | 本地行为测试与调用方编译，按差异补代表性 preset | 涉及下列风险时扩大验证 |
| ABI、公共头跨平台契约、插件、内存、并发、序列化或构建 | 按实际影响运行相关配置、失败路径及必要 consumer；仅改注释不扩大测试 | 核心机制改变、跨平台行为或关键集成批次完成时，合并前运行受影响平台的常规 CI；卸载等风险按需增加 Stress |
| 仅版本号或包元数据 | 版本常量/运行时查询、包版本及受影响安装 consumer | 改变链接、导出或依赖契约时扩大到常规 CI |
| 发布候选 | 发布清单规定的最终提交验证，默认使用常规矩阵 | 宣布支持但无法验证的平台阻塞该发布范围；不得用历史结果充数 |

## 手动运行与记录

PR 按相对目标分支的累计差异选择验证。提交、推送、开 PR 本身不增加检查。修复后优先重测失败路径，合并前补齐累计范围。复用旧证据时记录原 SHA、配置和仍适用的原因。
先核对目标提交和已有运行。等效检查已排队或正在运行时，跟踪该次结果。
本机无法覆盖某项风险时，可在授权范围内针对已推送的分支选择单项。Linux 和 Windows
使用 `preset` 指定[常规矩阵](#常规矩阵)中的完整预设名，Linux Stress 使用 `suite` 选择 `asan` 或 `tsan`。
以下命令按需选用，`<branch>` 替换为实际分支。

```sh
gh run list --commit <完整SHA>
gh workflow run ci.yml --ref <branch> -f profile=quick
gh workflow run ci.yml --ref <branch> -f profile=full
gh workflow run ci.yml --ref <branch> -f profile=release
gh workflow run linux.yml --ref <branch> -f preset=profiling
gh workflow run linux.yml --ref <branch> -f preset=linux-clang-ubsan
gh workflow run windows.yml --ref <branch> -f preset=windows-msvc-static-release
gh workflow run linux-stress.yml --ref <branch> -f suite=tsan
```

直接调用平台工作流时，省略选择参数或选择 `full` 运行该工作流的默认完整组合。Linux 发布验收还需显式添加 `-f contracts=true`，补齐无异常、最终链接与 Android 检查。每周定时运行保留全部常规组合。
Web 仍只有一个任务。单项复验不能替代项目要求的完整验收。

```sh
gh workflow run linux.yml --ref <branch>
gh workflow run windows.yml --ref <branch>
gh workflow run linux-stress.yml --ref <branch>
gh workflow run emscripten.yml --ref <branch>
```

记录运行 URL、head SHA、环境、通过/失败和未验证范围。
Linux、Windows 和 Linux Stress 按工作流、分支或标签、触发方式和选择范围分组。
Linux 额外按 contracts 分组，Web 按调用工作流、引用和触发方式分组。普通分支同组新运行取消执行中的旧运行。main 与 release/* 保留执行中的运行，排队任务仍可能被替换，发起前先查重。
旧运行的取消或部分通过不代表新提交通过。
需要等待时使用已确认的 run ID 查看结果，不通过空提交反复触发观察 CI。

版本开发期间，目录或命名空间迁移、调用方调整、测试修正，默认在本机运行受影响的构建、测试和必要的安装消费验证。提交、推送、子 PR 合入临时集成分支，以及修正后 SHA 变化，本身都不触发手动 Actions。

多个模块完成集成并达到版本计划约定的验收条件时，集中运行受影响平台的常规 CI。若开发中遇到本机无法复现的平台问题，可提前运行能够回答该问题的最小远端检查。发布候选按发布清单验证最终 SHA。

本机验证的 preset 与命令以构建指南为准；普通 PowerShell 中使用 MSVC 包装脚本。
发生 OOM 时降低并行度，失败后保留日志，不排除失败测试或降低检查等级换取通过。

### 构建契约专项

需要复验 CaorsBuild 的语言探测、最终链接或无异常配置时，在手动 Linux 检查中添加
`-f contracts=true`。该开关默认关闭，可以和 `-f preset=linux-gcc-static-release` 一起使用。
常规矩阵和每周计划不额外运行专项。

- GCC 静态 Debug 将整库及调用方以 `-fno-exceptions` 编译。正常执行与可恢复错误共用同一入口，
  致命错误由独立子进程校验诊断位置、消息和终止处理器退出码。
- [独立构建消费者](../../tests/cmake/toolchain_consumer/CMakeLists.txt)从安装前缀加载 CaorsBuild，
  仅对静态 C 目标启用 ASan 与 UBSan，检查 C++ 最终链接和执行。
- Android 使用 NDK r29、arm64-v8a 和 API 28，验证 AUTO 默认共享、宿主显式 OFF 和平台分类。
  再分别构建静态库与共享库，安装后从独立 CMake 工程消费，检查共享库和下游共享宿主的 ELF 加载段满足 16 KB 对齐要求。

### Android 专项

通过已有的 Linux 工作流单独触发，默认不附加其他契约作业。

```sh
gh workflow run linux.yml --ref <branch> -f preset=android-arm64
gh workflow run linux.yml --ref <branch> -f preset=android-emulator
```

`android-arm64` 复用发布验收中的交叉构建检查。`android-emulator` 仅手动运行，在支持 KVM 的 Ubuntu runner 上
[构建](../../scripts/android_build.py)一套 x86_64 静态测试程序，依次在 Android 15 的 4 KB 和 16 KB 镜像上
[执行](../../scripts/android_emulator.sh)。镜像启动超时、实际页大小不符或任一测试失败均使作业失败。
模拟器测试范围和本地运行方法见[构建指南](../guides/build.md#android-模拟器专项测试)。

## 合并与发布的提交身份

日常合并记录实际测试过的提交；若之后修改了代码、配置或依赖，应按影响补验证。
纯文档收口可以说明与已验证提交的差异，不把它描述为重新运行过测试。
发布按[发布流程](release.md)冻结提交。仅当实际测试、制品和进入主线的提交 SHA 一致时复用完整验收。临时合并提交、相同文件树或分支名均不足以证明身份。

自动化目标与未实施项见[发布自动化方向](../roadmap.md#发布自动化)。

## 通用基准可运行性

linux-clang-release 和 windows-msvc-release 复用已构建库，额外构建 caors_benchmarks，
运行单轮 smoke 并上传日志，再检查开发依赖离线配置。来源快照专用基准已随资源模块删除。
不增加矩阵组合，不设耗时阈值；smoke 仅证明程序可运行，不作为性能验收。

## Windows 编译缓存

统一 CI 的 `quick`、`full` 和每周任务对普通分支启用 sccache。Windows 单独调用默认关闭，可用
`gh workflow run windows.yml --ref <branch> -f preset=windows-msvc-release -f compiler_cache=true` 选择启用。
指定 `compiler_cache=false` 可独立复验干净构建。

[启动器](../../.github/actions/setup-sccache/action.yml)下载固定版本并验证摘要。缓存按预设、实际 MSVC 和 LLVM 版本、
启动器配置与预设文件隔离，优先恢复当前提交，其次恢复同前缀缓存。未命中时正常编译，作业成功后保存新键。
只缓存编译器结果，测试、安装、迁移和基准检查仍按预设执行。命中统计见作业摘要。

统一 `release`、发布分支和标签不使用编译缓存。分平台验收保持 Windows 默认关闭。
选择缓存的作业名带 `(sccache)`，发布脚本核对作业全名时会拒绝这些记录。

## 开发依赖缓存

依赖准备步骤仅缓存 vendor/cache 的 archives/sources，键包含平台、依赖集合及清单/缓存实现摘要；
避免只含 Catch2 的缓存抢先保存后，完整基准缓存无法更新；依赖缓存不包含锁、staging 或编译产物。既有 Linux Clang Release 与 Windows MSVC Release 任务同时
构建通用基准，执行最小 smoke 并重新离线配置，验证 ctrack 和 Catch2 缓存完整；不新增矩阵组合。
