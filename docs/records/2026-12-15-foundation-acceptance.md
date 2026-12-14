<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 基础库主线验收

## 范围和复查方法

本轮核验 [v0.264 任务归档](history/caors-implementation-v0264.md)中 Caors 负责的必需实现与独立消费。
工程版本仍为 0.12.0。以下验证针对开发提交，未生成新标签或公开制品。
各批源码和原始工作流见[分批集成验证](2026-12-15-foundation-integration.md)。

主线提交 `52ef6ac3d129efd179e527dd0d633709c7181f9f` 与受测分支 `cd8845b695a1f6deb348213c04dd4ae54448c0c6` 的 Git 树相同。
在主线提交按[CI 策略](../guides/ci.md)手动运行并核对工作流的 head SHA 和各项结果。

[Linux 8/8（含 GCC 整库无异常、Android 交叉链接）](https://github.com/synchronized/caors-core/actions/runs/49382084086)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49382084355)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49382084054)、[ASan 压力与 TSan 并发 2/2](https://github.com/synchronized/caors-core/actions/runs/49382083982) 全部通过。
本机另用 MSVC x64 Debug 共享配置执行 CTest 146/146。Emscripten Release 静态配置下 Node 14/14、Chrome 158 宿主通过，整库和调用方同时禁用异常时专项 2/2。

### 基线和依赖

- 从[初始审计](2026-12-14-foundation-baseline.md)到[接口迁移](2026-12-14-foundation-contracts.md)，逐项核对原任务与测试。178 个唯一 ID 中有 14 个独立研究项，其余 164 项含交付门禁。任务类别只用于分类。
- 从[任务依赖图](history/caors-implementation-v0264.md#n90-a-完整实施任务-dag)提取前置、后继两栏。范围只展开实际存在的 ID，组合取笛卡尔积，去重后 67 行对应 571 条边。含条件边的保守图拓扑排序覆盖全部 178 个节点。共享验收与接入方责任单独核对。
- 对 Windows 动态 SDK 的 267 个非 detail 公共头生成单个 C++20 翻译单元，在安装路径启用 GLM 零到一深度和异常。用 libclang 遍历归属于这些头的具名声明，共 4,396 行、4,175 个不同的非空 USR、3,381 个不同限定名。未发现迁移前 11 个领域的旧子命名空间声明。单头编译、实际链接和插件验证分别检查包含依赖、符号和寿命。
- 原研究项 014、037、044、062、089 的观测或设计结论见相应归档行。其余研究按[后续触发条件](../plans/caors/implementation-plan.md#后续触发条件)处理，不推导性能或兼容性保证。

## 领域验证

以下范围指向原任务的逐项结果，列出共享验证的代表性断言。Native 专属的多线程和动态卸载仅在适用配置验收。

| 原任务范围 | 核验重点与证据 |
| --- | --- |
| [008、010–022](history/caors-implementation-v0264.md#m1-platform) | [环境](../../tests/platform/system/environment_test.cpp)校验 UTF-8、缺失和副本，浏览器验证宿主边界。[工具链消费者](../../tests/cmake/toolchain_consumer/CMakeLists.txt)检查 C/C++ 探测、AUTO、宿主覆盖及静态库最终链接。 |
| [030–045](history/caors-implementation-v0264.md#m2-memory) | [预算和外部交付](2026-12-14-buffer-budget.md)覆盖额度回滚、非空切片最后释放、完成与取消竞争。模拟后端持有期结束后才归还预算。 |
| [050–063](history/caors-implementation-v0264.md#m3-core) | [错误分类](../../tests/error/category_test.cpp)和[插件身份](../../tests/meta/plugin_identity/plugin_identity_test.cpp)检查同名分类区分、跨模块身份、资源归还和代码卸载顺序。 |
| [070–091](history/caors-implementation-v0264.md#m4-async) | [容量及关闭](../../tests/execution/manual_executor/manual_executor_test.cpp)覆盖满载重试、增长期关闭和预留许可。[定时器](../../tests/async/runtime/timer_test.cpp)、[终态](../../tests/async/runtime/outcome_test.cpp)与[写入完成](../../tests/async/runtime/write_completion_test.cpp)核对超时、失败、取消和所有权。 |
| [100–107](history/caors-implementation-v0264.md#m5-jobs) | [25 项复验](2026-12-15-jobs-verification.md)记录绑定、执行、子图、Lane 与多域。另用[安装组件](../../tests/installed_package/components/async_jobs.cpp)验证失败不发布与图复用。 |
| [120–138](history/caors-implementation-v0264.md#m6-data) | [补丁](../../tests/data/value/patch_test.cpp)和[规范编码](../../tests/serialization/value/canonical_test.cpp)检查锚点、预算和固定向量。[独立身份消费者](../../tests/installed_package/consumer/stable_type_id.cpp)检查跨进程身份与代际隔离。 |
| [150–172](history/caors-implementation-v0264.md#m7-logger) | [日志测试](../../tests/diagnostics/logger/logger_test.cpp)验证绑定、替换、缓冲、重入与最终水位。错误快照在卸载后仍能读取。 |
| [180–200](history/caors-implementation-v0264.md#m8-trace) | [追踪](../../tests/diagnostics/trace/trace_test.cpp)和[计数](../../tests/diagnostics/counter/counter_test.cpp)核对跨代捕获、迟到结束、协程切换、饱和及并发采样。 |
| [210–221](history/caors-implementation-v0264.md#m9-math) | [矩阵与旋转](../../tests/math/basic/math_test.cpp)、[投影](../../tests/math/basic/checked_projection_test.cpp)与[组件消费者](../../tests/installed_package/math_component/math.cpp)覆盖反向深度、退化几何和姿态。 |
| [230–241](history/caors-implementation-v0264.md#m10-consumers) | [独立工程](../../tests/installed_package/CMakeLists.txt)在移动安装前缀后重新配置。验证组件依赖、持有切片、状态迁移和布局。真实 GPU、设备、编辑器、物理与场景事务分别由下游验收。 |

## 交付演练

- 250–252、256 使用[本地打包脚本](../../scripts/verify_local_package.py)在干净工作树从指定提交的 Git 归档构建。运行两次，分别指定 `--linkage STATIC` 与 `--linkage SHARED`，使用预填的 `--archives` 和不同的新 `--output` 路径。CaorsBuild 单独安装，无需启用 C++。SDK 由独立项目消费，动态运行时另用普通和协程两个程序启动。
- 253–255 结合上述主线工作流与[无异常专项](../guides/ci.md#构建契约专项)。无异常调用方执行正常、可恢复失败和取消路径，致命路径在独立进程检查消息、位置和退出码。Windows 只验证禁用异常的调用方。Android 仅验证 arm64 交叉链接，未测真机。Web 限单线程静态。
- 257 的[升级指南](../guides/upgrade-from-v0-12.md)记录破坏性变更。宿主和插件需一起重新编译。
- 258 的下表为本地交付演练。每行的 manifest 保存源提交、编译器、文件明细、依赖来源及归档摘要。正式发布仍须核对[发布清单](../checklists/release-readiness.md)规定的版本、标签、实际分发文件和发布后下载结果。

Windows x64，Ninja、MSVC 19.41.34123.0、Release。源码归档含 1,167 个文件，离线归档含一个固定版本的 GLM 源码包，独立模块含 7 个文件。动态运行时含 DLL 与两份许可。静态方式无需 DLL。

| 链接 | SDK 文件 | 迁移后消费 | release-manifest.json 的 SHA-256 |
| --- | ---: | ---: | --- |
| STATIC | 762 | 32/32 | `ec58e7e6cbceeb124d6826ae8b57647887b69f9c74f9a3ea949d777538ffc8b6` |
| SHARED | 763 | 32/32 | `d1ac8562d10ae1b4af45a9b739697afca827c478ca21b98f935026e80f51b38e` |

GLM 固定提交 `8d1fd52e5ab5590e2c81768ace50c72bae28f2ed`，离线源包 SHA-256 为
`36eefbae41503e6822e8d9e1b4cc85c6a6621f17676f6258aaf0a64c2de0a09c`。
检查原始 copying.txt 中的 MIT 选项，保留完整原文和项目许可。固定归档中未发现另附 NOTICE。
Catch2 与 ctrack 仅用于开发，未把其第三方源码打入 SDK 或运行时。
在两套制品的独立副本分别添加意外文件、破坏校验清单、修改 manifest 或源码归档，八次均被[校验器](../../scripts/verify_release_download.py)拒绝。
