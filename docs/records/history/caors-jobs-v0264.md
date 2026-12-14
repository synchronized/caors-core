---
document_id: caors.jobs-implementation-plan
version: "0.264"
design_status: confirmed_direction_candidate_release_schedule
implementation_status: stages_a_to_f_released
verification_status: pending_target_review
caors_release_baseline: "0.12.0"
updated: 2026-12-14
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS Jobs 专项复验计划归档 · v0.264

以下保留专项复验前的原始计划和历史状态。25 项实际结果见[作业扩展复验](../2026-12-15-jobs-verification.md)。

实施状态与验收证据按 [DAP / B06](../../plans/caors/governance.md) 分离记录；任务规划不证明源码状态，候选接口按 L1–L3 授权及实际依赖核验细化。

## 1. Codex 使用方式与权威来源

本文件面向 synchronized/caors-core 独立仓库。与 [Caors Jobs Design](../../design/jobs.md) 一起提供给 Codex；后者 CJ01–CJ140 是目标契约，最新一致性决议优先于历史草案。Gneiss 文档仅供接入背景，不是 Caors 编译依赖。历史发布基线 v0.10.0；当前仓库记录 v0.12.0 发布 commit `f224bbee63c69f790bf9c2928685843933b4432b`，JOB-000–009 历史归档，B–F 25 项 Verify 已有[逐项复验记录](../../records/2026-12-15-jobs-verification.md)；实施前核对当前 HEAD、工作树及全库 Roadmap，禁止覆盖用户已有改动。候选 API 不是当前接口。不得假设内部源码路径或测试命令；先从 CMake、CI、目录树定位。保留 C++20、snake_case、现有错误/内存约定和模块依赖。不得自行提交、推送、发布版本或修改 Gneiss。

支持单任务、相关批次及持续计划实施。默认按 Caors Implementation Plan 的 Hard Dependency DAG 选择可执行任务；共享实施可批次化，但每个 JOB ID 保留独立验收结论。先核验现有实现与差距，再做必要修改并运行适用测试。遇到设计冲突、ABI 变更、无法验证的平台或异常策略，记录阻塞并请求决策，不以静默降级代替契约。未运行的测试不得标为通过。

## 2. 历史发布与当前复验

仓库 v0.11.0 交付 A，v0.12.0 交付 B–F。下表为原型阶段的历史安排，不决定当前发布范围。现行 25 项 Verify 按目标契约与已发布行为的差异逐项判定。

本文件保留 JOB-010–054 的独立专项 Verify 任务。当前 Jobs 扩展实施任务 CAORS-101–105、消费者任务 CAORS-106/107，以及 JOB 与 CAORS 的协调映射，以 Caors Implementation Plan 为唯一活动 DAG 权威；本文件不创建第二份依赖图。

| 阶段 | 任务 | 候选软件版本 | 历史 Gneiss 门禁（非当前交接条件） |
|---|---|---|---|
| A 基础驱动 | JOB-000–009 | v0.11 | 基础 Jobs 接入 |
| B 复用与算法 | JOB-010–015 | v0.12 | 推荐，非最小原型门禁 |
| C 执行协议 | JOB-020–024 | v0.13 候选 | 否 |
| D 动态子图 | JOB-030–033 | v0.13 或后续 | 否 |
| E Lane | JOB-040–044 | 后续 | 否 |
| F 多执行域 | JOB-050–054 | 后续 | 否 |

阶段版本及当时的 Gneiss 门禁列为历史规划，不定义当前 Caors 完整版本范围或 Caors→Granit→Gneiss 开发顺序。实际 A 为 v0.11.0，B–F 为 v0.12.0；B–F 已发布，当前保留25项 JOB Verify 任务。D 可使用一次性许可，持续 Driver 非必要前提；E/F 不必等待 D；F 的动态域映射依赖 D。Reentrant Graph、Work Stealing、Tree Reduction、Sort、物理 Worker 隔离按测量另立任务。

## 3. 阶段 A：历史基础执行（无待办）（CJ01–13、CJ128–140）

阶段 A 原始任务全部移至第 11 节；保留以下契约作为回归要求。

### A 阶段实施约束

现有 scheduler(executor_ref,batch_size,max_pumps) 保留；新增 API 草案见 Design。先审计再决定内部类型拆分。Manual 与 Inline 不依赖 Executor，但观察者的 Async 恢复仍需自身许可。静态接纳失败无节点启动、Busy/许可归还。终态可见前旧 Run 释放 Graph 执行权且不再调用 Callable；完成通知锁外，历史句柄不阻止 drain。终态观察建立 happens-before；Failed > Cancelled > Succeeded，终态不可变。明确回调重入与旧驱动清理的线性化点。任何可能失败的准备在发布前完成。

## 4. 阶段 B：Binding 与算法（CJ27–39、CJ55–70）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-010 | Verify — 保留现有 typed builder/graph 与 run_binding；验证类型约束、显式借用及 move-only 参数。 | 非模板执行核心；不依赖 Meta；明确 owned/borrowed、const、move-only 失败所有权；错误类型拒绝 |
| JOB-011 | Verify — 验证 submit_bound 三驱动接纳失败保留 binding、终态释放及历史句柄。 | 三驱动统一；独立 Run identity；同 Graph 默认 Busy；终态后尽早释放 Binding/Workspace，历史观察有效 |
| JOB-012 | Verify — 复用 partition_grain、index_range、parallel_for_blocks；验证尾块、取消及 Scratch。 | 固定 grain 基线，半开区间、尾块、空输入、非法参数；job_context/Scratch；块内取消；自动分块仅提示 |
| JOB-013 | Verify — 复用 fragment builder/append；验证分配失败不留下部分拓扑。 | 轻量 entry/exit 或等价边界；失败不留下半构建 fragment（具体 Builder 回滚或候选策略先定稿）；Standalone/Inline 复用构建逻辑 |
| JOB-014 | Verify — 复用 transform/reduce/scan；验证重叠、固定块序、原位 scan、取消与空输入。 | 明确重叠及部分输出；固定块序 Reduce，不静默改变浮点分组；Scan inclusive/exclusive；空输入及取消竞争 |
| JOB-015 | Verify — 复用现有算法；专项核验分配失败及无异常路径，复用历史 benchmark。 | 审查 make_shared、Builder 分配及 noexcept；异常启用/禁用按仓库策略；比较重建/复用、粒度、分配和初始化成本 |

不保证 const Callable 可重入；不引入第二套 Graph。算法输出可能在取消竞争中已修改，领域事务使用私有候选。强输入保证需先完成可失败准备再 noexcept 接管；不满足条件时明确较弱保证或预构造方案。

## 5. 阶段 C：Execution 协议（CJ71–85）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-020 | Verify — 复用 continuation_permit::adopt；验证单次消费、释放及资源寿命。 | 类型化受控擦除；明确分配失败、单次消费/释放、代码与 allocator 生命周期 |
| JOB-021 | Verify — 复用第三方适配器测试；核验失败保留 item、关闭兑现及排空。 | 投递失败保留 Work Item、关闭后兑现已预留许可、排空、并发、适配器寿命 |
| JOB-022 | Verify — 复用 driver_slot/driver_action；验证合并唤醒、停止及重排队。 | Idle/Queued/Running/Released；单轮次、合并唤醒、无 lost wakeup；有限批次重新排队 |
| JOB-023 | Verify — 复用 driver_executor_ref、Manual/Pool reserve_driver；验证 idle drain 和关闭。 | 基础 executor_ref 不强制新增方法；Idle Slot 计入 drain；停止与业务取消分离 |
| JOB-024 | Verify — 复用 scheduler::with_drivers；验证全局席位、每 Run 上限、关闭竞争及性能。 | 一次性后端保留；区分每 Run max_pumps 与 Scheduler 全局上限；长链许可数量、混合负载、关闭竞争测试及 Benchmark |

先证明状态机与关闭协议，再接入 Jobs。持续许可不保证 CPU 时间或无限动态节点容量。不要以长期循环或忙等待替代重新排队。

## 6. 阶段 D：Structured Subgraph（CJ40–54、CJ132–133）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-030 | Verify — 复用现有子图预算接口；joined_test 已覆盖默认拒绝及逐次预算，补验累计、深度和失败原子性 | 复用 Builder；动态节点属于 Run；限制 live/total/depth；失败不发布半子图 |
| JOB-031 | Verify — 复用 joined_test 父回调收尾及父失败用例；补验 Scratch 释放与父后继可见性 | 父回调返回及 Scratch 清理后发布；父失败不启动未发布子图；父逻辑完成等待子图终态；无阻塞嵌套 |
| JOB-032 | Verify — 复用自动子图取消及旧轮次排空用例；补验 Close/接纳竞争及失败传播 | 取消/接纳线性化；Close 拒绝顶层但允许资源约束内子图；一次性许可关闭失败安全收尾；失败传播与内存可见性 |
| JOB-033 | Verify — 复用 parallel_for_joined 与历史 static/joined benchmark；补验各驱动、递归及故障 | 自由函数复用子图；各驱动测试、递归上限、分配故障及性能 |

不允许任意修改父 DAG，不默认 Detached，不公开独立子 Run，不保存父调用栈。父 Scratch 不延长。持续 Driver 仅优化接纳。

## 7. 阶段 E：Lane（CJ86–105）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-040 | Verify — 复用 Lane 接纳接口；补验稳定地址、独立容量、创建失败 | 默认 Lane 保留；稳定地址及借用寿命；独立容量；创建失败无残留 |
| JOB-041 | Verify — 复用 lane_contract_test 加权机会用例；补验 Pool 并发上限 | 正数 weight/limit；无工作 Lane 跳过；权重是机会非 CPU 时间；无抢占或硬延迟保证 |
| JOB-042 | Verify — 复用 Lane 关闭兑现和 Driver 合并唤醒用例；补验 Pool Close 与 idle drain | 许可绑定原 Lane；Driver 重排队；独立关闭、Pool 关闭、Idle 许可排空 |
| JOB-043 | Verify — 复用 Manual Lane 加权用例；补验 Web 有限推进 | 单线程 Web 共享选择语义；有限 poll；不引入阻塞 |
| JOB-044 | Verify — 复用扩展 benchmark 的 P95/P99、吞吐、利用率；补验外部 Pump 与实际混合负载 | P95/P99、吞吐、Worker 利用率、外部 Pump 不计入 Lane Work Item 并发；动态配置后续按测量 |

不提供无限期 Pause；不把 Lane 当固定线程或 Worker Reservation。降低并发度不抢占在途工作。

## 8. 阶段 F：Multi Executor Graph（CJ106–127）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-050 | Verify — 复用 domains_test 缺失及重复绑定拒绝；补验非法域及默认域 | 默认域、Required/Preferred、Domain 与 Run Binding 分离；缺失/重复/非法绑定拒绝 |
| JOB-051 | Verify — 复用多域接纳归还许可用例；补验全部资源先接纳及跨域可见性 | 全部必要资源非阻塞预留后发布；失败归还；同 Executor 多域；跨域 happens-before |
| JOB-052 | Verify — 复用 Required 拒绝外部推进、Inline/wait/help 禁止、Preferred 协助用例；补验全部入口 | Required 不绕过；Preferred 合法协助；首版多域 wait/help_until 禁止；Inline 拒绝 Required |
| JOB-053 | Verify — 复用子图默认继承及显式映射用例；补验非法映射和 Affinity 不降级 | 默认父域，显式映射父 Run 已绑定域，不新增 Executor 或降级 Affinity |
| JOB-054 | Verify — 复用发布矩阵及 domains_test；补验跨域取消、关闭、回调及两种驱动一致性 | Native/Web、跨域失败取消、完成线程契约、关闭竞争及排空；一次性/持续后端一致规则 |

不引入第二个 Scheduler，不把 DAG 变为 Coroutine Workflow，不替代 Gneiss Frame Scheduler。

## 9. 通用验收与任务报告模板

每个 JOB 保留独立验收结论；普通任务仅在原实施计划集中记录任务 ID、验收范围及 Commit/CI 证据引用。详细日志由 CI Artifacts 保存；仅复杂并发、性能基线、重大 ABI 或发布事项保留独立长期记录。使用仓库已有 CI、测试框架及 sanitizer 配置；若支持 ASan/UBSan/TSan 则记录实际运行结果，不能用 sanitizer 替代并发契约测试。禁止通过 sleep 作为唯一并发正确性证明；使用可控同步点复现竞争。不得用假实现、跳过测试或无条件成功掩盖错误。

阶段 A 门禁：现有自动驱动回归通过，Manual/Inline/Targeted Pump 可用，Native 与单线程 Web 语义测试通过，静态接纳故障无泄漏/永久 Busy，关闭可排空，API 文档与固定 commit 可复现。未通过则不得宣称 Gneiss 基础 Jobs 接入已验收。Gneiss 的 Scene/Asset/World 纵向原型仍需独立验收。

## 10. 当前审计入口（替代历史首任务）

固定 HEAD `99db6521cfff3004f43a301811e7e816f4dafc9e`，阶段 A 原交付已全部归档；B/C 已完成接口及算法头文件审计，11 项转为专项验收；D–F 14 项亦转为 Verify；继续核验完整实现体、专项断言与实际执行证据；优先复用现有记录与测试，不重新实施已存在功能。

## 11. 历史验收归档（不属于待实施）

以下十项原交付任务关闭于历史证据范围；新增契约或当前版本回归由对应剩余任务验收，不重复执行历史发布。

| 任务 | 原范围 | 原验收 |
|---|---|---|
| JOB-006 | 一致性及故障注入 | CJ128–135：Busy/终态、观察存储、接纳回收、失败优先、happens-before；旧 Driver 不触碰新 Run；关闭/取消/完成竞争 |
| JOB-007 | Native/Web 验收 | Windows x64、Linux x64、单线程 wasm32 按仓库 CI 实际配置；Web 不阻塞等待；报告其他平台未验收 |
| JOB-009 | 文档及发布候选 | 更新实际 API reference、升级指南、测试报告；固定可复现 commit；发布须用户另行授权 |

- [JOB-006 记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-12-jobs-admission-consistency.md)
- [JOB-007 记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-12-jobs-platform-acceptance.md)
- [JOB-009 记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-12-jobs-source-candidate.md)

JOB-006 仅关闭静态基础阶段交付；无异常及动态子图不在其历史验收范围。JOB-007 Windows/Web 历史 658/658，Linux 后续发布记录报告六组通过；JOB-009 候选 SHA 36d5404b5890127ee9313fac3083ab8e63977055。当前 HEAD 未重新运行测试。

B–F 25 项已纳入 v0.12.0 发布，剩余表格是待核验范围，不是从零开发指令。scheduler.h 已证实 manual_drive、execute_inline、targeted pump、typed binding、with_drivers、subgraph_limits、domain binding 接口存在；具体实现及逐项证据待核验。

### 阶段 A 剩余历史交付归档

| 任务 | 原范围 | 原验收 |
|---|---|---|
| JOB-000 | 只读审计 graph_data/run_state/scheduler_state、实际 Queue/Permit、Scratch、Busy、取消、完成、异常配置、CMake/CI | 输出真实路径、符号、行号、调用链、现有/目标差距矩阵、风险、实际构建命令；不改生产代码 |
| JOB-001 | 基线行为测试 | 空图、环、重复边、失败独立分支、取消、Busy、许可不足、关闭、完成通知、Scratch；记录当前行为与目标差异，不把旧缺陷固化为目标 |
| JOB-002 | 内部统一节点执行核心 | 保留现有 executor-driven 接口及行为（明确批准的契约修正除外）；统一 claim/context/execute/finalize/propagate/notify；无用户回调或析构在内部锁中 |
| JOB-003 | 显式 manual_drive 构造及接纳 | 无 Executor 预留；有限节点 pump；close 后继续推进，drained 正确；取消和空图终态 |
| JOB-004 | execute_inline 自由函数 | 私有独占 Run，当前线程执行，不等待其他执行设施，不推进无关图；禁止 Job 内嵌套驱动 |
| JOB-005 | targeted pump(run,budget) | 校验归属，预算为实际节点数；不推进其他 Run；保留普通跨图 pump；不承诺抢占 |
| JOB-008 | Benchmark | 普通函数、Inline、Manual、自动驱动；长链、宽图、fork/join、不规则 DAG、混合负载；记录环境、参数、分配、延迟及原始结果 |

- [JOB-000 历史记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-09-jobs-source-audit.md)
- [JOB-001 历史记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-09-jobs-behavior-baseline.md)
- [JOB-002 历史记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-09-jobs-execution-core.md)
- [JOB-003 历史记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-09-jobs-manual-drive.md)
- [JOB-004 历史记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-12-jobs-inline.md)
- [JOB-005 历史记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/docs/records/2026-12-12-jobs-targeted-pump.md)
- [JOB-008 历史记录](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/benchmarks/results/2026-12-12-jobs-drivers.md)

历史证据：JOB-002 Windows Debug Jobs 连续 100 次、Web 11/11；JOB-003 50 次及 Web 11/11；JOB-004 两端各 1/1；JOB-005 Windows 10 次及 Web 1 次。JOB-008 固定 ba33d2ebe94e90d1b87d8ff0cf4d1824dc70bdf1，53760 样本，未测饱和吞吐及实际帧负载。JOB-000/001 的历史缺口不视为通过；后续修复见 JOB-002/006。以上非当前 HEAD 重跑证据。B–F 25 项待逐契约审计；当前回归与下游接入仍需验收。

### B/C 源码审计（v0.205）
固定 HEAD 99db6521cfff3004f43a301811e7e816f4dafc9e。读取 graph.h、parallel.h、driver.h 及 docs/records/2026-12-13-v0-12-0-acceptance.md。发布 SHA f224bbee63c69f790bf9c2928685843933b4432b，Linux 6、Windows 4、Web 1、Linux Stress 2 组历史通过；未逐任务核验测试或重跑。B/C 保留 11 项 Verify，不默认重写；若发现差距再转换实施规格。标准分配失败与禁用异常行为仍待核验。

### CA-Audit-03 第四批（v0.206）
固定 HEAD 同上。B/C 测试定义已定位；D–F 14 项转 Verify，原验收不删。A 归档 10，B–F Verify 25，无新增任务。仅核验测试名称及部分断言，未重跑；完整 scheduler.cpp、append、故障注入及逐任务 CI 映射仍待审计。
- [tests/jobs/scheduler/binding_test.cpp](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/tests/jobs/scheduler/binding_test.cpp)
- [tests/jobs/scheduler/joined_test.cpp](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/tests/jobs/scheduler/joined_test.cpp)
- [tests/jobs/scheduler/domains_test.cpp](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/tests/jobs/scheduler/domains_test.cpp)
- [tests/execution/manual_executor/lane_contract_test.cpp](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/tests/execution/manual_executor/lane_contract_test.cpp)
- [tests/jobs/admission/allocation_test.cpp](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/tests/jobs/admission/allocation_test.cpp)
- [benchmarks/results/2026-12-13-jobs-extensions.md](https://github.com/synchronized/caors-core/blob/99db6521cfff3004f43a301811e7e816f4dafc9e/benchmarks/results/2026-12-13-jobs-extensions.md)
扩展 benchmark 功能 SHA 8d362c8e8318a5bea0bb2185466425e072b4b565；Windows/Web binding rebuild 3.8/7.4 µs、reuse 1.8/5.4；once chain 17.3/25.95、persistent 10.4/16.1。历史测量非产品阈值。

## CA-Audit-07 验收执行批次
原 JOB-000–009 历史归档不变；25 项 Verify 可共享七组执行批次：010–011 Binding；012–015 Algorithms；020–021 External Executor；022–024 Driver；030–033 Subgraph；040–044 Lane；050–054 Domains。不是新增任务，不合并或删除逐项验收要求；每个 ID 独立记录证据与归档结论。

## CA-Audit-07 第十批（v0.222）
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`。完整读取 byte_buffer_test.cpp、category_test.cpp、allocation_test.cpp；math_test.cpp、glm_contract_test.cpp 仅测试名称及相关断言选段。CAORS-031/060/210/211/214/103 原任务细化；054 未取得新证据，保持原范围。JOB-030–033 共享 joined 故障扫描，其他 JOB 仍保留原验收。未执行测试，不关闭任务；下一步以固定版本实际验收清单和 F01 为主，不继续无限重复静态审计。
