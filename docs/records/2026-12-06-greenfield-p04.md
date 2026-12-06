<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P04 插件卸载与代码寿命

[实验分支提交 eab0ceec](https://github.com/synchronized/caors-core/tree/eab0ceec/tests/prototypes/greenfield-p04)在 [P03 模块域](2026-12-06-greenfield-p03.md)之上构建完整 CAORS 共享 Runtime、一个宿主和一个动态加载的插件。实验针对[插件代码寿命契约](../plans/greenfield/prototype-validation-plan.md#p04-dll-lease--卸载)。宿主是唯一的卸载执行者，插件的静态析构向宿主写入一次计数，用于验证加载器实际卸载了本代映像。

## 两种宿主策略

- 显式静止期。宿主先停止接入新工作，断开事件，排空并等待任务，然后退出持有插件对象、资源、注册代和计划的作用域。期间请求卸载得到“等待静止期”。此方案依赖宿主能列举并控制全部使用者，运行时无法发现自行保存的裸指针。
- 分类凭证。宿主给可能独立存活的所有者附带凭证。任务连同凭证从队列移动到在途调用；复制计划同时复制凭证。关闭准入和变更计数受同一把宿主锁保护。释放时先销毁插件载荷，再归还凭证。宿主可重试卸载并查询仍忙的来源，最后一次释放返回后，由宿主在锁外关闭动态库。

| 依赖插件代码的来源 | 宿主在卸载前核实的行为 |
|---|---|
| 擦除存储、拥有对象 | 分别执行插件提供的析构操作和完整对象 deleter，各一次 |
| PMR | 宿主容器通过插件资源申请空间，释放时回到同一资源一次 |
| Meta 注册代 | 关闭准入后仍可用旧代查询插件登记的属性 |
| Serialization 计划 | 放下宿主的注册代后，旧计划仍能采集整数 87。单独保留的计划副本仍会阻止卸载 |
| 事件 | 已连接的回调可完成一次广播，断开后相应凭证释放 |
| 任务 | 任务已出队并停在插件代码内时，宿主仍须等待。插件任务进入宿主提供的暂停回调后，由宿主放行并等待线程退出 |

每种策略运行两轮。第一轮最后释放保留的计划副本，第二轮最后退出在途任务。每轮再次关闭时析构计数均保持为一。凭证路径另运行 32 次准入与关闭竞争：若申请成功则卸载报告事件占用，否则关闭后拒绝申请。竞争线程不调用插件代码。

## 验证

Windows x64 MSVC 19.41 Release 的两项用例各连续通过 25 次。[对照提交的 Linux 运行](https://github.com/synchronized/caors-core/actions/runs/47634471427)中，Clang 的两项卸载用例均超时，当时由宿主和插件分别操作同一个标准库闩锁。最终用例由宿主回调统一执行等待与唤醒，宿主等待任务进入的期限为 5 秒。修订后的 [Linux GCC 14 与 Clang 18 Release](https://github.com/synchronized/caors-core/actions/runs/47634897107) 均通过两项 P04 用例和两项 P03 Meta 回归。

[宿主作用域用例 74e9ff67](https://github.com/synchronized/caors-core/commit/74e9ff67)直接用公共接口持有 DLL 和会话。面板在宿主放下自己的注册代与计划集后，通过所持副本成功采集旧数据。宿主关闭任务队列、断开事件、等待在途调用返回，再离开会话作用域。用例先核对插件对象及资源已销毁、卸载计数仍为零，一轮显式调用 `close()`，另一轮让句柄析构，两轮卸载计数均为一。Windows MSVC Release 的三项 P04 用例各连续通过 10 次；[Linux GCC 14 与 Clang 18](https://github.com/synchronized/caors-core/actions/runs/47637492403) 均通过三项 P04 及两项 P03 Meta 用例。

## 取舍与复现

v0.10 已采纳[宿主卸载契约](../plans/greenfield/contracts.md#宿主卸载插件)。分类凭证保留为对照实验。

配置实验分支的 `tests/prototypes/greenfield-p03/meta`，构建 Release 目标 `p04_host`，运行 `ctest --test-dir <build> -C Release -R "^p04\." -V`。凭证成本采用单线程、每组十万次复制并释放、五组取中位数。Windows x64 MSVC 19.41 Release 的两轮结果分别为 33.54 与 33.52 ns，Linux GCC 14 的两轮为 13.17 与 13.77 ns，Clang 18 为 14.36 与 13.79 ns。三种构建中凭证均为 16 字节。显式静止期无需为每个借用复制凭证。这项测量仅覆盖本原型的无竞争计数开销，不能代表游戏帧耗时或争用延迟。
