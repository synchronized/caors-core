<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 基础库 M0 基线审计

2026-12-14 在 `docs/baseline-audit` 核对 [v0.264 实施计划](../plans/caors/README.md)。
固定源码为 `969631d2801c89710241162922ec6a106d1c3ac1`，开始时工作区干净。
本轮覆盖全库文件清点和下列调用链抽查。CAORS-000 的全量符号解析、逐项消费者检查及其余契约映射仍待完成。

## 基线与复现

- CAORS-001 从 [v0.12.0 发布记录](2026-12-13-v0-12-0-acceptance.md)追溯到 `f224bbee`。分别以该提交和[文档包基线](history/caors-design-baseline.md) `99db6521` 执行下列比较，两次均无差异。
  当前工作流已采用共享 [dev-flow](../../.agents/skills/dev-flow/SKILL.md)。历史测试只用于定位证据。
- 按 Git 跟踪文件统计，`include/caors/` 有 302 个 .h 或 .hpp（含 detail），`src/` 有 97 个 .cpp，`tests/` 有 242 个 .cpp（含宿主和插件）。
  [库目标](../../src/CMakeLists.txt)还从模板生成 version.h，消费者使用 `caors::caors` 和 C++20。
  [依赖目录](../../cmake/caors_dependency_catalog.cmake)固定 GLM 1.0.3、Catch2 3.15.0。
- [全局表](../plans/caors/implementation-plan.md)在任务依赖图之前有 178 个不重复的 CAORS 行，含实施 77、验证 57、集成 20、研究 15、发布 9。
  [Jobs 专项](../plans/caors/jobs-implementation-plan.md)另有 10 项历史任务与 25 项复验，沿用原编号。

```powershell
git status --short --branch
git rev-parse HEAD
git diff --name-only f224bbee 969631d2 -- include src cmake tests scripts .github CMakeLists.txt CMakePresets.json
git diff --name-only 99db6521 969631d2 -- include src cmake tests scripts .github CMakeLists.txt CMakePresets.json
cmake --list-presets
.\scripts\msvc.ps1 -Preset windows-msvc-debug -Fresh -Jobs 8
```

CAORS-003 使用 Windows x64、MSVC 19.41.34123.0、Debug 共享库，测试已启用。原缓存记录了迁移前的源码目录，使用 `-Fresh` 重新配置。
首轮构建成功，CTest 127/132 通过。五个正向配置用例读到旧路径，另五个 WILL_FAIL 用例也受到旧缓存影响。
备份并移出 `build/windows-msvc-debug/tests/cmake/` 下三个 parent_* 与七个 catch_* 嵌套构建目录后，
执行 `.\scripts\msvc.ps1 -Preset windows-msvc-debug -Action test`，132/132 通过，用时 80.54 秒。
LastTest.log 确认五个反向用例分别触发 Catch2 目标缺失或 Catch2、ctrack 版本检查。
本轮仅建立 Windows 共享库基线。静态库、Linux、Web 和完整无异常配置未在本轮运行，须在对应环境补验，仍阻塞跨配置验收。

## CAORS-000 符号和寿命

按跟踪的头文件扫描声明，再查调用点。以下文件数按文件去重，范围为上述头文件和源码、测试、示例、基准的 .cpp。
文本检索只能定位候选，不能排除别名、宏、ADL 或模板实例化产生的冲突。

| 任务 | 基线事实 | 实施前还要核对 |
| --- | --- | --- |
| 008 Data | [value.h](../../include/caors/data/value.h) 的 value、value_tag，[path.h](../../include/caors/data/path.h) 的 value_path、value_step 和 [patch.h](../../include/caors/data/patch.h) 的 value_patch 均在 caors::data。错误名为 path_error、patch_error。[构建器](../../include/caors/data/builder.h)按 record、sequence、map 拆分。 | 对照 [CNP20](../design/namespace-policy.md) 核对构建器职责、错误类型重命名与导出符号。直接匹配这七个 data:: 名称的文件有 61 个，含头文件 9、实现 15、测试 35、基准 2。 |
| 008 Meta | [Meta 路径](../../include/caors/meta/value/value_path.h)也声明 value_path 和 value_step，支持 optional_step。[存档迁移接口](../../include/caors/serialization/record_migration.h)显式依赖 Data 路径。 | 保持原生对象访问和存档路径分离，检查非限定查找、重载与路径转换。 |
| 008 Core 与 Async | [owned_object](../../include/caors/core/owned_object.h)、[erased_storage](../../include/caors/core/erased_storage.h) 属于 core，[task](../../include/caors/async/task.h) 属于 async。 | 根命名空间迁移前核对前置声明、特化、协程返回类型和独立安装消费者。 |
| 050、060、063 | [error](../../include/caors/base/error.h) 的显式 bool 返回 failed()，[result](../../include/caors/base/result.h) 返回 has_value()。静态 error::ok() 在[常量测试](../../tests/error/status_test.cpp)有调用。文本 .succeeded( 命中 24 个测试文件和 1 个基准文件。 | 按 [CCE45–49](../design/core-error-lifetime.md) 区分接收者，另查条件表达式和模板约束。保留 result 的成功语义，回归零值、分类和跨库消费者。 |
| 127、134、138 | [declared_type_guid](../../include/caors/identity/type_guid.h) 取 traits 中的 guid，[冻结计划测试](../../tests/serialization/value/plan_guid_test.cpp)覆盖根值、普通标识和映射键。扫描范围内未命中 stable_type_id 或 fingerprint。 | 追踪等价实现和持久编码，再决定强类型身份及逻辑 Schema 指纹的增量范围。 |

[registry_builder::build](../../src/caors/meta/registry_builder.cpp) 应用批次后先验证再冻结，成功才移交 registry_ref。
[动态模块测试](../../tests/meta/module_lifetime/host.cpp)打开三个共享库，在作用域内等待异步方法返回，退出后检查析构次数和原资源占用。
[构建条件](../../tests/meta/module_lifetime/CMakeLists.txt)限定共享库。该场景中库句柄仍存活，不能据此断言在途卸载安全。

### 两个消费者样本

- [索引定位测试](../../tests/meta/value/indexed_location_test.cpp)第 17、67、85 行分别引入 caors、meta 和非限定的 value_path。
  在构建目录复制该文件，沿用 compile_commands.json 中对应的 MSVC 宏、包含路径、C++20 和警告设置，用 /Zs 做语法检查。
  原文件退出 0。在副本开头包含 `caors/data/path.h` 并加入 `namespace caors { using data::value_path; }` 模拟目标名称可见性，
  第 87 行报 C2872，退出 2。仅将该处声明改成 `meta::value_path path{index_step{1}};` 后退出 0。
  这是名称查找实验，未引入兼容别名，也未验证 ABI。
- [type_data::set_static_data](../../src/caors/meta/detail/type_data.cpp) 返回 error。
  [注册构建器](../../src/caors/meta/registry_builder.cpp)第 72–77 行用 `if (!status)` 在成功时继续登记，用 `if (status)` 在失败时返回诊断。
  迁移时分别对应 ok() 和 failed()，仅搜索 succeeded() 会漏掉这两个分支。

## CAORS-002、004、005 首批证据与处置

| 原任务 | 已定位的实现或断言 | 仍需验证的边界 |
| --- | --- | --- |
| 011–014 | 在 include、src、tests 检索 getenv、GetEnvironmentVariable、_wgetenv、environ、environment_variable、secure_getenv 无命中。 | 保留研究分类，核对其他封装及 Web 宿主来源，再决定环境读取范围。 |
| 030–031、051–054 | [存储](../../tests/core/foundation_storage/storage_test.cpp)检查调整后的基类视图、完整析构及失败释放，[字节缓冲](../../tests/core/byte_buffer/byte_buffer_test.cpp)有独立断言。 | 复用现有测试，跨库归还与无异常配置分别取证。 |
| 070、090、100、105 | [runtime](../../include/caors/async/runtime.h)分开处理关闭和排空。[续体](../../tests/async/runtime/continuation_drain_test.cpp)覆盖满队列与关闭交错，[子图](../../tests/jobs/scheduler/joined_test.cpp)覆盖预算、父失败和取消排空。 | 将 090 和 105 放在同一批次检查 Scope 预留、失败回滚和真实清理时点，分别记录结论。 |
| 128–131、136–138 | [离线 Schema](../../tests/serialization/value/data_schema_test.cpp)覆盖中间快照及字段变换，[记录迁移](../../tests/serialization/value/record_migration_test.cpp)检查相邻升级、无效契约和失败保留输入。 | 记录迁移中未知字段有拒绝断言。另查作者数据保留场景、缺步、同版本不同指纹以及跨平台规范字节。 |
| 150、180 | [区间测试](../../tests/diagnostics/trace/trace_test.cpp)覆盖异常退出、递归保护和工作线程交付。 | 单独核对接收端解除注册与在途回调寿命。 |
| 213、215 | [透视投影](../../include/caors/math/projection.h)已有有限与正无穷远面分支，未见显式 Reverse-Z 选项。 | 先核验 213 的深度映射，再验证 215 的退化平面与边界分类。 |

### 编号与依赖检查

从 N9.0-A 到“共享实施与共享验收”之前取表格前两列，展开顿号分组和闭区间，仅对两列都含任务号的 67 行建图。
原表对 193 的前置范围包含自身，Python graphlib 报环 193 → 193。将上界修至 192 并同步 B4。
修订后按任务对去重得到 571 条候选边，编号全部存在，178 个节点均可拓扑排序。
该检查按上限展开“适用能力”，不把条件边当成统一门槛，也不判断未编号的消费者条件是否已满足。

按[硬依赖](../plans/caors/implementation-plan.md#n90-a-完整实施任务-dag)，先补齐 000 和 002 的证据，再由 004 确认差距、005 核对依赖。
008 与 050 都影响 063，008 还影响 138 和 241。先以 Data 路径和错误条件表达式为两组消费者样本，分别检查源码兼容与二进制边界。
本轮未修改生产接口，未按 007 关闭任务。

## CAORS-006 历史性能证据

按 CSV 数据行汇总 samples，逐行检查 P50 ≤ P95 ≤ P99。两份表都含 Windows 和 Web 各三轮。
[驱动结果](../../benchmarks/results/2026-12-12-jobs-drivers.csv)共 210 行、53,760 个样本，
[扩展结果](../../benchmarks/results/2026-12-13-jobs-extensions.csv)共 114 行、22,290 个样本。
两份均为聚合数据，未重新采样。饱和吞吐和真实帧负载仍缺本次证据，涉及性能结论时需在固定环境补测。
