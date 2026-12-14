<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Async Coordination — v0.264
## CAE01–44 的基础库责任

下表提取已确认接入语义中 Caors 需要提供或验证的部分。右栏用于划分消费者责任，不向基础库引入领域依赖。任务数字为 CAORS 后缀，范围仅作追踪。签名与实际 API 由固定源码核验。

| 来源 | Caors 行为与验收 | 消费者责任 |
|---|---|---|
| CAE01–04 | 071–072：Task 惰性、仅移动、单消费者；保持受控转移。 | 共享加载使用共享操作；不可移动值由拥有句柄或稳定存储交付。 |
| CAE05–09 | 086–088：共享操作与完成源分离；取消一个等待不终止外部生产者。 | 领域维护操作状态，实际结束前保活后端所需状态。 |
| CAE10–16 | 070、074、090：区分 close、cancel、join 和两类句柄的取消语义。 | Application 组织 runtime 和领域 scope tree，外部协调者不得等待自身或祖先；领域负责外部取消。 |
| CAE17–21 | 073、078–080、087：接纳、异步终态、业务结果分别观察，续体按合法执行域交付；第三方预留复用 JOB-020/021。 | IO loop 通过完成源提交，禁止直接恢复任意业务代码。 |
| CAE22–24 | 075–077：终态、交付、排空与存储释放分别验证，实际结束后尽早释放执行成员。 | 历史结果仍须保活 allocator 和代码。 |
| CAE25–28 | 073、091：串行 Executor 只串行执行工作项；挂起不提供跨段独占。 | 恢复时重新验证访问权与版本。 |
| CAE29–31 | 只提供通用执行设施。 | Asset Control 首版绑定 Game Thread；同步 acquire 限合法域，后台同步接纳按需扩展。 |
| CAE32–34 | 078–080、091：保留异步失败与业务错误两层；无异常配置验证正常取消和可恢复失败。 | 显式处理两层结果。 |
| CAE35–38 | 081–083、089：组合终态不保证成功，撤回等待不隐式取消生产者；异构观察为研究。 | 超时后仍须跟踪在途资源。 |
| CAE39–44 | 040–043、084–088、091：Native/Web 共享业务语义，预算等待不得循环 yield，额度唯一交付。 | Web 宿主有限推进，关闭时维持必要交付，不阻塞等待。 |

Web 验收时令一个外部操作跨多次宿主推进才结束。在等待者取消、关闭接纳后，检查宿主仍可返回，尚未清理的操作不被计为已排空。再交付真实终态，核验清理只发生一次、历史观察安全。基础库使用独立模拟生产者，真实 IO 和画面推进由下游验证。

## CAE45–84 已确认行为

以下细化 CAI20–23。

| ID | 契约 |
|---|---|
| CAE45 | 保留惰性单消费者 Task |
| CAE46 | Task 与外部 Operation 职责分离 |
| CAE47 | 保留受控 Symmetric Transfer |
| CAE48 | 分段转移不等于 Yield |
| CAE49 | 受控 Awaiter 接入 |
| CAE50 | 执行存储与观察状态分离 |
| CAE51 | 实际结束后尽早清理 |
| CAE52 | 历史结果不保活 Frame |
| CAE53 | 不强制分别分配 |
| CAE54 | Ready 不等于领域回收或 Scope 已排空；等待者取消不证明生产者终态 |
| CAE55 | 已移交结果遵守自身所有权 |
| CAE56 | 历史 Operation 不访问已销毁 Scope |
| CAE57 | 验证结果 Allocator 寿命 |
| CAE58 | 正常取消不默认 Fatal |
| CAE59 | 契约违规与正常失败分离 |
| CAE60 | Admission、Outcome、Business Result 分离；Cancellation 不默认等同 Business Error；允许显式领域转换，Waiter 取消不等于 Producer 取消或资源可释放（B05-D05） |
| CAE61 | 不强制 Task 返回 Result |
| CAE62 | 非抛出终态观察 |
| CAE63 | 无异常取消不依赖捕获 |
| CAE64 | 保留可选异常传播；执行边界明确异常处理，无异常构建独立正常失败路径（B05-D04） |
| CAE65 | 不默认 Flatten |
| CAE66 | 动态 Operation 组合 |
| CAE67 | 同类型 Shared 优先 |
| CAE68 | 异构观察按需 |
| CAE69 | When All 等待终态 |
| CAE70 | When Any 不取消其他生产者 |
| CAE71 | Group Cancel 仅撤回等待 |
| CAE72 | 明确就绪选择规则 |
| CAE73 | 单消费者外部 Completion |
| CAE74 | Shared/Unique 交付契约分离 |
| CAE75 | Unique Move-only |
| CAE76 | 最多交付一次 |
| CAE77 | 共享内部设施 |
| CAE78 | 未交付结果安全释放 |
| CAE79 | 放弃不默认取消生产者 |
| CAE80 | 实际终态与等待取消分离 |
| CAE81 | 遵守领域销毁契约 |
| CAE82 | 与 Budget Wait 联合验收 |
| CAE83 | 合法 Executor 恢复；co_await 不保证切换线程、Yield 或下一帧；区分允许 Inline Dispatch、非当前调用栈 Enqueue、Yield、指定执行域恢复，具体 API 待核验；状态发布前或不合法持锁路径不得调用不受控用户代码，保留合法 Inline 路径（E01-D03） |
| CAE84 | 不绕过 Permit 和 Scope |

## 实施与验收
CAI20-A/B/C：完整状态审计、执行成员提前清理、历史 Handle/Scope/Allocator 测试。单 State 清理优先，不强制两次分配。
CAI21-A/B/C：正常取消非 Fatal、非抛出观察、Native/Web 无异常验收。as_result 外层捕获不能修复底层 Fatal。
CAI22-A/B/C：同类共享操作按[组合等待](../reference/tasks.md#组合已启动的任务)处理。
CAORS-089 保留已有异构 join 句柄组合。共享操作的动态组只观察终态，各自类型和值仍由原句柄管理。
当前没有必须抹除外部操作类型的调用点。若下游需要混合不同所有权或不同运行时，先明确其取消、
取值与执行域约束，再评估额外观察接口。
CAI23-A/B/C/D/E：单消费者状态机、移动交付、取消/完成/放弃竞争、Reservation/Writer、GPU Owner 验收。已实现 [unique_operation 和 async_outcome](../reference/tasks.md#非抛出观察)，两种交付模式共用 completion_source。生产者实际结束前保活外部资源；无人消费结果按领域合法执行域销毁。
历史审计记录（实施顺序见全局任务 DAG）。固定源码 2eb59bee7dd173680b9d712e7d2f4feae54ada1e；task/completion/when/as_result 已读，runtime 前段已读，完整 Awaiter/Spawn 待审计。未编译测试。
