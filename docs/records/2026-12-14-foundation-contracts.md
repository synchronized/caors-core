<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 基础库首批接口迁移与验证

2026-12-14，Windows x64、MSVC 19.41、Debug。基于 [M0 审计](2026-12-14-foundation-baseline.md)，
在 `feature/foundation-contracts` 验证工作区，代码与构建改动收录于 `8e32e419`、`1feae5c1`、`c4f96a61`。
本记录只覆盖以下场景，完整范围由[全局计划](history/caors-implementation-v0264.md)维护。

## 变更和证据

| 关联任务 | 实际核对内容 | 后续验证 |
| --- | --- | --- |
| 008、063、138、241 | Core、Data、Async 声明与调用迁入根命名空间，Meta 路径使用明确限定。[索引测试](../../tests/meta/value/indexed_location_test.cpp)区分两种路径。 | 仍须审计其他领域的名称和定制点，明确统一 value_builder 如何承接现有三种构建器。所有跨二进制消费者都需重编译。 |
| 050、060 | [error](../reference/error.md) 去掉布尔转换和静态 ok，成功构造改用空初始化。result 保留成功分支布尔转换。首轮独立安装发现 SHA-256 更新仍依赖旧转换，已改用 failed() 并通过两轮安装消费。 | 真实下游项目尚未迁移，跨项目交付前检查其源码与插件。 |
| 010、016 | [CaorsBuild](../guides/build.md#单独使用-caorsbuild) 可单独安装，测试覆盖无语言加载、重复加载、显式 OFF、Web 拒绝共享、未知目标与来源冲突。 | 已验证 Windows 与 Web 构建。其他目标工具链与 sanitizer 最终链接仍需实测。 |
| 030、031、051 | [缓冲区回归](../../tests/core/byte_buffer/byte_buffer_test.cpp)覆盖等价标签资源复制、归还统计、零长与嵌套切片、分配失败保留旧值。另跑分配器与基础存储测试。 | 预算随底层分配保活属于 032–033，本轮未实现。 |
| 070、100、JOB-030 | [关闭排空](../../tests/async/runtime/continuation_drain_test.cpp)在续体仍占用席位时检查未排空。[子图](../../tests/jobs/scheduler/joined_test.cpp)验证累计额度拒绝第二次接纳及下次运行重新计费。 | 仍需覆盖深度、独立失败路径和其他 JOB 契约。 |
| 190、213 | [独立读数与峰值](../reference/diagnostics.md)覆盖下降、极值与并发采样。[反向深度](../reference/math.md)覆盖左右手、有限和无限远面、退化输入。 | 尚未覆盖完整诊断会话、215 视锥和下游 GPU 消费。 |

## 运行记录

- 共享库使用 `.\scripts\msvc.ps1 -Preset windows-msvc-debug -Jobs 5`，136/136 项通过，含动态库与插件边界。
- 静态库在 VS 开发环境用 Ninja 和 `-DCMAKE_BUILD_TYPE=Debug -DCAORS_LIBRARY_TYPE=STATIC -DCAORS_BUILD_BENCHMARKS=ON -DCAORS_DEPENDENCY_OFFLINE=ON`。
  专项 CTest 10/10 通过，覆盖 async.runtime、core.byte_buffer、core.foundation_storage、data.value、diagnostics.counter、error、
  jobs.scheduler、math.basic、memory.allocator 和 platform.system。caors_benchmarks 与 caors_foundation_benchmarks 链接成功，未作性能测量。
- 按[安装验证脚本](../guides/build.md#安装验证脚本)执行共享库 Debug 安装与重定位，两个前缀各 29/29 通过。
  随后新增的可选测试模块用 `cmake --install build/windows-msvc-debug --component CaorsBuild` 指定独立前缀，
  以该前缀配置 [build_consumer](../../tests/cmake/build_consumer/CMakeLists.txt) 通过。
- 在 `7b8326e3` 加载本机 Emscripten 5.0.6 环境，用
  `emcmake cmake --preset emscripten-static-release -B build/contracts-web -G Ninja -DCAORS_DEPENDENCY_OFFLINE=ON` 配置，
  `cmake --build build/contracts-web -j 6` 构建，`ctest --test-dir build/contracts-web --output-on-failure --timeout 90` 通过 12/12。
  按 [Web 工作流](../../.github/workflows/emscripten.yml)将安装包和副本分别传给两个独立构建的消费者，均通过 24/24。
  本机保留原前缀，重定位检查覆盖副本消费，未模拟原前缀消失。
  设置 CHROME_PATH 后运行 `node tests/web/browser_test.cjs build/contracts-web/tests/web`，
  Chrome 158.0.8127.108 的单线程作业图、协程恢复与关闭排空通过。
- 本机 WSL 组件未启用。Linux、无异常完整矩阵和 Windows 静态全量未执行。
  合入主线前按 [CI 策略](../guides/ci.md)在对应工具链完成专项与平台检查，失败或缺失的必要检查阻塞合入。
