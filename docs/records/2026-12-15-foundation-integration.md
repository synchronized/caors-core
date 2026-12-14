<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 基础库分批集成验证

## 核验方法

按受测提交查询 GitHub Actions 的 workflow_dispatch 记录，逐次核对结论。
对每个合并提交执行 `git diff --quiet <merge> <merge>^2`，确认与实际受测分支的完整文件树相同。
下表 42 次工作流均成功，13 次树比较均返回 0。检查对应各行提交，后续版本仍需按风险重新验证。

| PR | 受测提交 | main 合并 | 范围 | 工作流 |
|---|---|---|---|---|
| [#106](https://github.com/synchronized/caors-core/pull/106) | `51265f98` | `baaed3d1` | 内存预算、外部交付 | [Linux Stress](https://github.com/synchronized/caors-core/actions/runs/49325652472)、[Linux](https://github.com/synchronized/caors-core/actions/runs/49325651652)、[Windows](https://github.com/synchronized/caors-core/actions/runs/49325651592) |
| [#107](https://github.com/synchronized/caors-core/pull/107) | `b972358e` | `a5a28893` | Core 拥有型诊断报告 | [Linux Stress](https://github.com/synchronized/caors-core/actions/runs/49334633976)、[Linux](https://github.com/synchronized/caors-core/actions/runs/49334634093)、[Windows](https://github.com/synchronized/caors-core/actions/runs/49334640667) |
| [#108](https://github.com/synchronized/caors-core/pull/108) | `8a5c9129` | `8916d9c1` | 异步结果观察 | [Linux Stress](https://github.com/synchronized/caors-core/actions/runs/49339374399)、[Linux](https://github.com/synchronized/caors-core/actions/runs/49339374621)、[Windows](https://github.com/synchronized/caors-core/actions/runs/49339384475) |
| [#109](https://github.com/synchronized/caors-core/pull/109) | `c3d3ee01` | `7c241856` | 作用域作业与取消 | [Linux Stress](https://github.com/synchronized/caors-core/actions/runs/49344729095)、[Linux](https://github.com/synchronized/caors-core/actions/runs/49344721801)、[Windows](https://github.com/synchronized/caors-core/actions/runs/49344717214) |
| [#110](https://github.com/synchronized/caors-core/pull/110) | `b8188eff` | `ac03aba5` | 平台环境、模块配置、Web 宿主 | [Emscripten](https://github.com/synchronized/caors-core/actions/runs/49350071498)、[Linux](https://github.com/synchronized/caors-core/actions/runs/49350078086)、[Windows](https://github.com/synchronized/caors-core/actions/runs/49350070660) |
| [#111](https://github.com/synchronized/caors-core/pull/111) | `0389b6dc` | `43538bd9` | 构建依赖与安装消费 | [Emscripten](https://github.com/synchronized/caors-core/actions/runs/49354980418)、[Linux](https://github.com/synchronized/caors-core/actions/runs/49354978975)、[Windows](https://github.com/synchronized/caors-core/actions/runs/49354977680) |
| [#112](https://github.com/synchronized/caors-core/pull/112) | `7afe21db` | `96886854` | 序列锚点、持久路径与规范编码 | [Linux 6/6](https://github.com/synchronized/caors-core/actions/runs/49360011108)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49360010916)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49360010923) |
| [#113](https://github.com/synchronized/caors-core/pull/113) | `7cd71132` | `18db9313` | 持久类型身份与迁移 | [Linux 6/6](https://github.com/synchronized/caors-core/actions/runs/49365815388)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49365823244)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49365815220) |
| [#114](https://github.com/synchronized/caors-core/pull/114) | `1b8fc7b6` | `67dabc4f` | 结构化日志与路由 | [Linux 6/6](https://github.com/synchronized/caors-core/actions/runs/49370435466)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49370448972)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49370435945)、[TSan](https://github.com/synchronized/caors-core/actions/runs/49370434871) |
| [#115](https://github.com/synchronized/caors-core/pull/115) | `19552196` | `5e219475` | 追踪、指标与 Jobs 复验 | [Linux 6/6](https://github.com/synchronized/caors-core/actions/runs/49374321299)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49374321457)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49374321287)、[TSan](https://github.com/synchronized/caors-core/actions/runs/49374321329) |
| [#116](https://github.com/synchronized/caors-core/pull/116) | `503f1848` | `867e202e` | 数学与独立安装消费者 | [Linux 6/6](https://github.com/synchronized/caors-core/actions/runs/49375075692)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49375075866)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49375086170) |
| [#117](https://github.com/synchronized/caors-core/pull/117) | `90d1798b` | `dc21b55a` | 公共命名空间与迁移指南 | [Linux 6/6](https://github.com/synchronized/caors-core/actions/runs/49375087833)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49375077438)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49375081881)、[ASan Stress 与 TSan](https://github.com/synchronized/caors-core/actions/runs/49375077538) |
| [#118](https://github.com/synchronized/caors-core/pull/118) | `cd8845b6` | `52ef6ac3` | 构建契约与离线打包 | [Linux 8/8（含专项）](https://github.com/synchronized/caors-core/actions/runs/49375271408)、[Windows 4/4](https://github.com/synchronized/caors-core/actions/runs/49375267998)、[Emscripten](https://github.com/synchronized/caors-core/actions/runs/49375280103) |

## 诊断集成

本地 MSVC 共享 Debug、Emscripten 静态 Release 分别执行 CTest，另用 Chrome 158 验证浏览器宿主。
以下提交是本机测量与验证的源码快照，后续合并以 PR 的最终提交与远端矩阵为准。

| 源码 | Windows | 安装 / 迁移 | Web | 专项 |
|---|---|---|---|---|
| `ffe63006` | 144/144 | 31/31、31/31 | 13/13，Chrome 通过 | 日志路由、关闭水位、重入、插件卸载后读取错误信息 |
| `b586ffaa` | 145/145 | 32/32、32/32 | 13/13，Chrome 通过 | 捕获代、延迟结束、有界事件、协程切片、作业观测、跨重置释放及泄漏快照 |

日志交付完成不保证数据落盘。Jobs 采集区分执行与等待，按运行显式启用。
内存统计仅覆盖经过所选资源的请求，各字段分别采样。
外部分析器、后台日志和额外导出格式为可选研究。

## 证据边界

- CAORS-045 等预算与外部交付断言见[本地验收](2026-12-14-buffer-budget.md)。
- 诊断与回调寿命对应[插件宿主](../../tests/platform/callback_lifetime/host.cpp)。
  CAORS-101、102 的失败取消、等待撤回见[作业测试](../../tests/jobs/scheduler/manual_drive_test.cpp)。
- CAORS-011–015、019–021 复验进程环境、受控构建配置及 Web 真实宿主。
  额外用 `-fno-exceptions` 同时编译 Web 静态库和消费者并运行禁异常入口通过。
  Windows 此处仅核验禁异常调用方。
- CAORS-017、018、022 复验离线依赖、包与父目标优先级、负例原因及独立安装消费。
  MSVC Debug 共享构建与 CTest 144/144，安装和迁移消费者各 29/29，
  Emscripten 静态构建 13/13，Chrome 158 通过。入口见[构建指南](../guides/build.md)。
- 这些结果不代替同一候选提交的[发布清单](../checklists/release-readiness.md)，
  也不覆盖下游项目或未运行的工具链。任务范围按[实施计划](history/caors-implementation-v0264.md)维护。
