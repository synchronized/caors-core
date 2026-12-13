---
document_id: caors.jobs-implementation-plan
version: "0.41"
design_status: confirmed_direction_candidate_release_schedule
implementation_status: stages_a_to_f_released
caors_release_baseline: "0.10.0"
updated: 2026-12-13
---
# Caors Jobs Implementation Plan — v0.41

## 1. Codex 使用方式与权威来源

本文件面向 synchronized/caors-core 独立仓库。与 [Caors Jobs Design](caors-jobs-design-v0.41.md) 一起提供给 Codex；后者 CJ01–CJ140 是目标契约，最新一致性决议优先于历史草案。Gneiss 文档仅供接入背景，不是 Caors 编译依赖。已知发布基线 v0.10.0，固定验收 commit `17b41c6e04be28e286e8517363c13ac6a88793eb`；实施前核对当前 HEAD、工作树及全库 Roadmap，禁止覆盖用户已有改动。候选 API 不是当前接口。不得假设内部源码路径或测试命令；先从 CMake、CI、目录树定位。保留 C++20、snake_case、现有错误/内存约定和模块依赖。不得自行提交、推送、发布版本或修改 Gneiss。

每次只实施一个任务或明确授权的一组任务；先列实际文件与差距，再做最小修改，编写对应测试并记录编译结果，执行时机见版本页。遇到设计冲突、ABI 变更、无法验证的平台或异常策略，记录阻塞并请求决策，不以静默降级代替契约。未运行的测试不得标为通过。

## 2. 阶段与发布建议

| 阶段 | 任务 | 软件版本 | Gneiss 门禁 |
|---|---|---|---|
| A 基础驱动 | JOB-000–009 | v0.11 | 基础 Jobs 接入 |
| B 复用与算法 | JOB-010–015 | v0.12 | 推荐，非最小原型门禁 |
| C 执行协议 | JOB-020–024 | v0.12 | 否 |
| D 动态子图 | JOB-030–033 | v0.12 | 否 |
| E Lane | JOB-040–044 | v0.12 | 否 |
| F 多执行域 | JOB-050–054 | v0.12 | 否 |

阶段 B–F 的统一验收及发布出口见 [v0.12.0](../../versions/v0.12.0.md)。阶段 B/C 可独立推进；D 可先使用一次性许可，持续 Driver 非必要前提；E/F 不必等待 D。F 的动态域映射依赖 D。Reentrant Graph、Work Stealing、Tree Reduction、Sort、物理 Worker 隔离按测量另立任务。

## 3. 阶段 A：基础执行（CJ01–13、CJ128–140）

| 任务 | 实施范围 | 验收 / 交付 |
|---|---|---|
| JOB-000 | 只读审计 graph_data/run_state/scheduler_state、实际 Queue/Permit、Scratch、Busy、取消、完成、异常配置、CMake/CI | 输出真实路径、符号、行号、调用链、现有/目标差距矩阵、风险、实际构建命令；不改生产代码 |
| JOB-001 | 基线行为测试 | 空图、环、重复边、失败独立分支、取消、Busy、许可不足、关闭、完成通知、Scratch；记录当前行为与目标差异，不把旧缺陷固化为目标 |
| JOB-002 | 内部统一节点执行核心 | 保留现有 executor-driven 接口及行为（明确批准的契约修正除外）；统一 claim/context/execute/finalize/propagate/notify；无用户回调或析构在内部锁中 |
| JOB-003 | 显式 manual_drive 构造及接纳 | 无 Executor 预留；有限节点 pump；close 后继续推进，drained 正确；取消和空图终态 |
| JOB-004 | execute_inline 自由函数 | 私有独占 Run，当前线程执行，不等待其他执行设施，不推进无关图；禁止 Job 内嵌套驱动 |
| JOB-005 | targeted pump(run,budget) | 校验归属，预算为实际节点数；不推进其他 Run；保留普通跨图 pump；不承诺抢占 |
| JOB-006 | 一致性及故障注入 | CJ128–135：Busy/终态、观察存储、接纳回收、失败优先、happens-before；旧 Driver 不触碰新 Run；关闭/取消/完成竞争 |
| JOB-007 | Native/Web 验收 | Windows x64、Linux x64、单线程 wasm32 按仓库 CI 实际配置；Web 不阻塞等待；报告其他平台未验收 |
| JOB-008 | Benchmark | 普通函数、Inline、Manual、自动驱动；长链、宽图、fork/join、不规则 DAG、混合负载；记录环境、参数、分配、延迟及原始结果 |
| JOB-009 | 文档及发布候选 | 更新实际 API reference、升级指南、测试报告；固定可复现 commit；发布须用户另行授权 |

### A 阶段实施约束

现有 scheduler(executor_ref,batch_size,max_pumps) 保留；新增 API 草案见 Design。先审计再决定内部类型拆分。Manual 与 Inline 不依赖 Executor，但观察者的 Async 恢复仍需自身许可。静态接纳失败无节点启动、Busy/许可归还。终态可见前旧 Run 释放 Graph 执行权且不再调用 Callable；完成通知锁外，历史句柄不阻止 drain。终态观察建立 happens-before；Failed > Cancelled > Succeeded，终态不可变。明确回调重入与旧驱动清理的线性化点。任何可能失败的准备在发布前完成。

## 4. 阶段 B：Binding 与算法（CJ27–39、CJ55–70）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-010 | 类型化 Binding API 原型 | 非模板执行核心；不依赖 Meta；明确 owned/borrowed、const、move-only 失败所有权；错误类型拒绝 |
| JOB-011 | Run Binding 实施 | 三驱动统一；独立 Run identity；同 Graph 默认 Busy；终态后尽早释放 Binding/Workspace，历史观察有效 |
| JOB-012 | 分块及 block-oriented for | 固定 grain 基线，半开区间、尾块、空输入、非法参数；job_context/Scratch；块内取消；自动分块仅提示 |
| JOB-013 | 静态算法组合 | 轻量 entry/exit 或等价边界；失败不留下半构建 fragment（具体 Builder 回滚或候选策略先定稿）；Standalone/Inline 复用构建逻辑 |
| JOB-014 | Transform、Reduce、Scan | 明确重叠及部分输出；固定块序 Reduce，不静默改变浮点分组；Scan inclusive/exclusive；空输入及取消竞争 |
| JOB-015 | 错误边界与性能 | 审查 make_shared、Builder 分配及 noexcept；异常启用/禁用按仓库策略；比较重建/复用、粒度、分配和初始化成本 |

不保证 const Callable 可重入；不引入第二套 Graph。算法输出可能在取消竞争中已修改，领域事务使用私有候选。强输入保证需先完成可失败准备再 noexcept 接管；不满足条件时明确较弱保证或预构造方案。

## 5. 阶段 C：Execution 协议（CJ71–85）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-020 | Permit 实现审计与第三方工厂原型 | 类型化受控擦除；明确分配失败、单次消费/释放、代码与 allocator 生命周期 |
| JOB-021 | 第三方契约测试 | 投递失败保留 Work Item、关闭后兑现已预留许可、排空、并发、适配器寿命 |
| JOB-022 | Persistent Driver 原型 | Idle/Queued/Running/Released；单轮次、合并唤醒、无 lost wakeup；有限批次重新排队 |
| JOB-023 | Manual Executor/Thread Pool 可选扩展 | 基础 executor_ref 不强制新增方法；Idle Slot 计入 drain；停止与业务取消分离 |
| JOB-024 | Jobs 共享 Driver | 一次性后端保留；区分每 Run max_pumps 与 Scheduler 全局上限；长链许可数量、混合负载、关闭竞争测试及 Benchmark |

先证明状态机与关闭协议，再接入 Jobs。持续许可不保证 CPU 时间或无限动态节点容量。不要以长期循环或忙等待替代重新排队。

## 6. 阶段 D：Structured Subgraph（CJ40–54、CJ132–133）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-030 | Joined Subgraph 接纳原型 | 复用 Builder；动态节点属于 Run；限制 live/total/depth；失败不发布半子图 |
| JOB-031 | 父子生命周期 | 父回调返回及 Scratch 清理后发布；父失败不启动未发布子图；父逻辑完成等待子图终态；无阻塞嵌套 |
| JOB-032 | 取消与关闭 | 取消/接纳线性化；Close 拒绝顶层但允许资源约束内子图；一次性许可关闭失败安全收尾；失败传播与内存可见性 |
| JOB-033 | Joined Algorithms | 自由函数复用子图；各驱动测试、递归上限、分配故障及性能 |

不允许任意修改父 DAG，不默认 Detached，不公开独立子 Run，不保存父调用栈。父 Scratch 不延长。持续 Driver 仅优化接纳。

## 7. 阶段 E：Lane（CJ86–105）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-040 | Pool-native Lane 接纳与所有权 | 默认 Lane 保留；稳定地址及借用寿命；独立容量；创建失败无残留 |
| JOB-041 | 并发限制与加权轮转 | 正数 weight/limit；无工作 Lane 跳过；权重是机会非 CPU 时间；无抢占或硬延迟保证 |
| JOB-042 | Permit/Driver/Close 集成 | 许可绑定原 Lane；Driver 重排队；独立关闭、Pool 关闭、Idle 许可排空 |
| JOB-043 | Manual Executor Lane | 单线程 Web 共享选择语义；有限 poll；不引入阻塞 |
| JOB-044 | 混合负载验收 | P95/P99、吞吐、Worker 利用率、外部 Pump 不计入 Lane Work Item 并发；动态配置后续按测量 |

不提供无限期 Pause；不把 Lane 当固定线程或 Worker Reservation。降低并发度不抢占在途工作。

## 8. 阶段 F：Multi Executor Graph（CJ106–127）

| 任务 | 范围 | 验收 |
|---|---|---|
| JOB-050 | 局部 Domain 与提交绑定 | 默认域、Required/Preferred、Domain 与 Run Binding 分离；缺失/重复/非法绑定拒绝 |
| JOB-051 | 多域 Ready Queue 与接纳 | 全部必要资源非阻塞预留后发布；失败归还；同 Executor 多域；跨域 happens-before |
| JOB-052 | 执行权限与等待 | Required 不绕过；Preferred 合法协助；首版多域 wait/help_until 禁止；Inline 拒绝 Required |
| JOB-053 | 动态域映射（依赖 D） | 默认父域，显式映射父 Run 已绑定域，不新增 Executor 或降级 Affinity |
| JOB-054 | 跨平台与关闭验收 | Native/Web、跨域失败取消、完成线程契约、关闭竞争及排空；一次性/持续后端一致规则 |

不引入第二个 Scheduler，不把 DAG 变为 Coroutine Workflow，不替代 Gneiss Frame Scheduler。

## 9. 通用验收与任务报告模板

每个任务记录：基线 commit/HEAD；实际修改文件；对应 CJ；API/ABI 影响；接纳线性化点及所有权；实际构建与测试命令、退出码、平台；故障注入覆盖；Benchmark 原始数据（适用时）；未验证项与下一任务阻塞。使用仓库已有 CI、测试框架及 sanitizer 配置；若支持 ASan/UBSan/TSan 则记录实际运行结果，不能用 sanitizer 替代并发契约测试。禁止通过 sleep 作为唯一并发正确性证明；使用可控同步点复现竞争。不得用假实现、跳过测试或无条件成功掩盖错误。

阶段 A 门禁：现有自动驱动回归通过，Manual/Inline/Targeted Pump 可用，Native 与单线程 Web 语义测试通过，静态接纳故障无泄漏/永久 Busy，关闭可排空，API 文档与固定 commit 可复现。未通过则不得宣称 Gneiss 基础 Jobs 接入已验收。Gneiss 的 Scene/Asset/World 纵向原型仍需独立验收。

## 10. 可直接交给 Codex 的首任务

```text
在 synchronized/caors-core 当前工作树执行 JOB-000，仅审计，不修改生产代码、不提交或推送。
读取 caors-jobs-design-v0.41.md 与 caors-jobs-implementation-plan-v0.41.md。
核对当前 HEAD 与 v0.10.0 固定验收 commit，定位实际 Jobs/Execution 实现、测试、CMake 与 CI。
输出 graph_data/run_state/scheduler_state 的真实所有权和调用链，说明节点 claim、依赖传播、Scratch、Busy、终态、回调、Permit 与 Drain 的线性化点。
逐项对照 CJ01–CJ13、CJ128–CJ140，区分已满足、需修改、未知、冲突；列实际文件和行号。
给出 JOB-001 的测试清单及可运行命令，明确未执行的测试。不得提前实现 Manual/Inline 或高级能力。
```

## 11. 状态

[v0.11.0 版本范围](../../versions/v0.11.0.md)采用阶段 A。[JOB-000 审计](../../records/2026-12-09-jobs-source-audit.md)、[JOB-001 自动驱动基线](../../records/2026-12-09-jobs-behavior-baseline.md)、[JOB-002 节点执行核心](../../records/2026-12-09-jobs-execution-core.md)、[JOB-003 手动调度](../../records/2026-12-09-jobs-manual-drive.md)、[JOB-004 同步执行](../../records/2026-12-12-jobs-inline.md)、[JOB-005 定向推进](../../records/2026-12-12-jobs-targeted-pump.md)与 [JOB-006 接纳回滚](../../records/2026-12-12-jobs-admission-consistency.md)已完成。[JOB-007 平台验收](../../records/2026-12-12-jobs-platform-acceptance.md)通过 Windows x64 与单线程 Web，Linux 六组按本轮范围留缺。[JOB-008 性能对照](../../../benchmarks/results/2026-12-12-jobs-drivers.md)已记录两端同负载的驱动、构图和分配成本。[JOB-009 源码候选](../../records/2026-12-12-jobs-source-candidate.md)已固定功能分支归档并整理升级说明。阶段 A 已随 v0.11.0 发布，最终主线 Linux、Windows、Web、并发专项与公开下载证据见[发布记录](../../records/2026-12-12-v0-11-0-acceptance.md)。既有故障和 Windows/Web 前置矩阵见[前置验收](../../records/2026-12-09-jobs-baseline-preflight.md)，后续阶段已纳入 v0.12.0。


### v0.12 功能候选

阶段 B–F 的代码、用例和测量入口已进入同一功能分支。阶段 B 的运行参数、片段、扫描与变换归约见 [Jobs 接口](../../../include/caors/jobs)。阶段 C 的第三方许可、可选持续驱动和阶段 E 的 Lane 共用 [Execution](../../../include/caors/execution)。阶段 D 与 F 共用同一个调度器，按提交预算管理结构化子图并执行局部域绑定。参数所有权、子图预算和二进制重编要求见 [Jobs 参考](../../reference/jobs.md)与[版本页](../../versions/v0.12.0.md)。

集中验收包括 [Jobs 行为和接纳故障用例](../../../tests/jobs)、[Execution 用例](../../../tests/execution)、跨平台安装消费及[扩展基准](../../guides/benchmarking.md)。功能提交 `8d362c8e` 的原生 MSVC 共享 Debug 全量 CTest 为 132/132，单线程 Web 为 12/12。MSVC 静态 Debug 上调度器与逐次分配故障注入另有 2/2 通过。集中验收发现并修复手动执行器配置可见性与调试迭代器代理分配失败，覆盖动态子图构建回滚。原生及 Web 各三轮的[测量结果](../../../benchmarks/results/2026-12-13-jobs-extensions.md)保留分位数、调用线程分配次数及混合负载吞吐。最终主线提交的验收与发布结果见[发布记录](../../records/2026-12-13-v0-12-0-acceptance.md)。
