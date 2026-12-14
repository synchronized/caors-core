<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 基础库实施计划归档 · v0.264

保留原任务、依赖图和导入时的设计审计。下文各审计阶段的待办描述只反映当时的判断。实际范围见[集中验收](../2026-12-15-foundation-acceptance.md)，继续工作前查看[活动计划](../../plans/caors/implementation-plan.md)。

[按领域查任务](../../plans/caors/README.md#按领域查任务) · [目标设计](../../design/README.md) · [任务依赖图](#n90-a-完整实施任务-dag)

实施状态与验收证据按 [DAP / B06](../../plans/caors/governance.md) 分离记录；任务规划不证明源码状态，候选接口按 L1–L3 授权及实际依赖核验细化。
CIP01–32 与 CA-A01–15 已确认；以下为剩余工作目录（CA-Audit-07 设计阶段收尾，集中验收入口），不是全部待开发。工作类型与实施/验收状态独立；Audit Pending 不授权生产代码修改。

首批变更和对应配置见[基础库接口迁移记录](../../records/2026-12-14-foundation-contracts.md)。下文固定修订的历史观察仅供追溯。

## 上游审计主题索引

CAI 编号只用于追踪，右栏指向已有任务。数字为 CAORS 后缀，JOB 单列。各任务类型、依赖和发布条件仍由下文原表确定。上游审计 CI01–18 与 CAC01–20 见 [Caors Coordination](../../design/architecture.md)。本计划的构建与发布表中 CI 指平台验收矩阵。

| 来源 | 当前验收边界 | 任务 |
|---|---|---|
| CAI01 | Freeze、别名、受控 Writer 与实际完成 | 031、035–036、045 |
| CAI02 | backing 计费、切片、峰值与失败；预算资源研究分列 | 032–034、043–045、231、235 |
| CAI03 | erased_storage 与 Callable 复用 | 051–054 |
| CAI04 | 有界拥有型诊断，构造失败保留原错误 | 055–058 |
| CAI05 | 模块和资源显式保活；062 为研究 | 059–062、255 |
| CAI06 | 异步预算、取消与交付 | 040–043、078–088 |
| CAI07 | 动态限额，已有凭证有效 | 038–043 |
| CAI08 | 失败策略，JOB-006 为历史证据 | 101 |
| CAI09 | await_job 接纳错误与实际终态 | 078–080、102 |
| CAI10 | 执行存储释放与历史观察分离 | JOB-011 |
| CAI11 | Graph、Run、Scratch 预算与失败回滚 | 103、JOB-011 |
| CAI12 | 复用 JOB-008 历史基准，区分等待与执行 | 104、193 |
| CAI13 | 第三方 Executor 的 Permit | 073、087、103、JOB-020/021 |

| CAI 主题 | 已确认设计 | 原任务入口 | 仍保留的边界 |
|---|---|---|---|
| CAI14 · Identified Sequence Stable Anchor | CDI37–45 | CAORS-121～124 | 具体 API 签名由授权实施规格细化；Gneiss 管理 Anchor Conflict。 |
| CAI15 · Structured Reference Path | CDI46–53 | CAORS-125～127 | Data Path / Meta Path 分离；Value Ref 不持久化。 |
| CAI16 · Canonical Value Encoding | CDI55–59 | CAORS-120、128～130；CAORS-131 Research | 具体数值、UTF-8、键排序及算法先审计再冻结；Hash Sink / 增量编码不自动进入版本门禁。 |
| CAI17 · Patch/Diff 性能与资源限制 | CDI60–64 | CAORS-128、132；CAORS-131/133 Research | 资源限制属于当前必需契约；独立 Hash Sink、增量编码及 Benchmark 研究不自动成为 Release Gate。 |
| CAI18 · Structured Identity Reference | CDI65–68 | CAORS-134～135 | 保留单 GUID Capability；复合地址使用 Record/Codec，不强制新增通用 Capability。 |
| CAI19 · Migration Callback Lifetime | CDI69–75 | CAORS-134、136～138 | 回调代码及捕获须保活；完整 Prefab Override Migration 归 Gneiss（CDI76）。 |

| 来源 | 当前验收边界 | 任务 |
|---|---|---|
| CAI20 | 核验提前清理与历史结果寿命，不强制分配布局 | 075–077 |
| CAI21 | 无异常配置的可恢复失败、正常取消与观察 | 078–080、083、091 |
| CAI22 | 动态同类型组合与取消；仅异构观察保留 Research | 081–083、089 |
| CAI23 | 外部唯一交付、放弃与实际完成；CBE14 联合研究单列 | 084–088、040–043 |
| CAI24 | Scope 先接纳、提交失败回滚、实际清理后归还；共享同一实现 | 090 → 105 |

## 实施原则

- CIP01: 原地增量完善；优先 Retain / Verify，必要时 Extend / Refactor / Replace / Retire
- CIP02: 不默认重写，不采用整体 Legacy Isolation；局部替换须有实际缺口与验收
- CIP03: 统一 CAORS 编号
- CIP04: 保留 JOB 编号
- CIP05: 设计与任务编号分离
- CIP06: 软件版本独立
- CIP07: CAORS-000–007 只读基线审计及状态、契约、消费者映射；记录 HEAD、工作区、API、Target、测试及 CI
- CIP08: 核对 HEAD
- CIP09: 核对任务状态
- CIP10: CAI 为能力需求，CAORS/JOB 为实施任务；复用现有编号，不重复立项
- CIP11: 明确范围
- CIP12: 明确非目标
- CIP13: 映射契约
- CIP14: 验收条件
- CIP15: 依赖决定顺序
- CIP16: 已满足且验证充分的任务移出当前待办，保留编号、契约及证据；实现存在但证据不足转为 Verify，确认缺口才实施；验收通过不强制修改源码。
- CIP17: 正确性优先；Core/Memory/Meta/Data 优先复用现有能力，不下沉 Gneiss 领域语义
- CIP18: 环境读取独立
- CIP19: 写入暂缓
- CIP20: Unique Completion 与 Budget 协调
- CIP21: Jobs 原计划权威；Async/Jobs 与下游领域 Scheduler 分离，先核验已有能力
- CIP22: Logger Trace 不强制串行
- CIP23: CF0–3 为具体能力验收门禁，不是整个阶段的串行门禁
- CIP24: 项目按 Caors → Granit → Gneiss 顺序正式实施；项目内部按实际 Task DAG 推进
- CIP25: 消费者责任
- CIP26: 零拷贝等可选优化不统一阻塞首版
- CIP27: 按 AGT01–10 支持单任务、相关批次及持续计划；默认在授权范围内持续推进。
- CIP28: 架构计划状态分离
- CIP29: Implemented 与 Verified 分离
- CIP30: 未测不通过
- CIP31: 审计后合并退役；公共 API 遵循 B06 授权，保留已确认命名及 Error/Result 调整；不默认永久 Alias，源码与 ABI 分别验收
- CIP32: 软件版本独立；上游验收后更新下游 Pin，公共变更提供 Migration Guide；不擅自提交推送发布

## 集中验收入口（CAORS-003 / 002 / 007）

固定审计 SHA `99db6521cfff3004f43a301811e7e816f4dafc9e`；历史发布 SHA `f224bbee63c69f790bf9c2928685843933b4432b`。实际执行先核对 HEAD、工作树及依赖 pin；不覆盖用户改动，不自行 checkout、提交、推送或发布。若实际 HEAD 不同，记录差异并重新核验受影响证据。

| 批次（非新任务 ID） | 原任务入口 | 执行范围 |
|---|---|---|
| Baseline | 000–003 | 从实际 CMake/CI 发现命令；记录配置、工具链、依赖及完整测试结果 |
| Foundation | 030–031、051–054、060–061 | 复用现有 storage、allocator、buffer、error 测试；补实际缺口 |
| Platform / ABI | 010、015–019 | 安装消费者、父 target、GLM、真实 DLL 边界；已确认 API 差距单独实施 |
| Execution / Async | M4 | 现有接纳、续体、取消、排空测试；无异常编译与运行分别记录 |
| Jobs | CAORS-100、JOB-010–054 | 七组共享验收，按原 JOB 逐项判定；历史 A 阶段只作回归 |
| Data / Meta | M6 | Registry、Value、Path、Schema、Codec、Migration；未知先核验 |
| Math | 210–211、214、216–217 | 复用现有测试；Reverse-Z 等缺口独立实施 |
| Diagnostics | M7–M8 | 现有 logger、buffer、trace、tracking 测试及模块寿命 |
| Consumer / Release | 005、007、M10–M11 | 按实际下游能力及平台记录技术门禁；进入 Granit 正式实施前须完成 Caors 当前完整版本验收 |

批次是共享执行环境，不授权整个模块修改。先运行现有测试；只为未覆盖契约补测试。P0 Windows/Linux static/shared、Web 单线程 static、无异常配置按适用性记录；不可用平台标记未运行，不用编译成功代替运行通过。执行时核验 Task ID、契约、源码、配置、命令及结果；按 EVD03–04/11–12 集中保存 ID、结果、验收范围和共享证据引用，详细日志默认不入 Git。结果为通过、失败、未运行或不适用（说明理由）；不得以批次通过自动关闭所有任务。CAORS-002 负责映射，007 仅在完整契约及适用验收充分时移出待办并保留历史。确认缺口沿原 ID 更新实施规格；未授权公共 API 变更先请求决策。Research 先调查，不默认改代码。

门禁以具体消费者所需契约为单位：Granit GPU Core 与 Gneiss Headless 的技术门禁独立；正式实施仍按 Caors → Granit → Gneiss 顺序；跨 DLL、Async、Jobs、Meta、Math 等按实际功能启用。任务级 Hard Dependency DAG 已在本计划的“N9.0-A 完整实施任务 DAG”中收敛；该 DAG 只表达必要前置，不把阶段编号串成全局串行链。源码 HEAD、实际消费者及验证证据仍须在执行时核对。

## M0 Baseline
契约：CIP（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-000 | **Verification** | 在[首轮审计](../../records/2026-12-14-foundation-baseline.md)基础上扫描安装 SDK 的公共声明。模块身份、借用与卸载由 019、060、061、138、170 和 219 补验。 |
| CAORS-001 | **Verification** | 对照历史发布逐项复核当前任务表。Jobs 历史交付和 25 项复验分别见[专项记录](../../records/2026-12-15-jobs-verification.md)。 |
| CAORS-002 | **Verification** | 各行记录实现、断言与适用边界。各领域共用的测试源与固定提交见[集中验收](../2026-12-15-foundation-acceptance.md)。 |
| CAORS-003 | **Verification** | [分批验证](../2026-12-15-foundation-integration.md)保留各 PR 原始工作流。主线同一提交的矩阵与压力结果见[集中验收](../2026-12-15-foundation-acceptance.md)。 |
| CAORS-004 | **Verification** | 从[基线处置表](../2026-12-14-foundation-baseline.md)逐项核对，沿原编号记录保留、补测、实施及下游责任，独立研究不作为验收结论。 |
| CAORS-005 | **Verification** | 已核对硬依赖、共用批次、独立消费者与交付门禁。[完整依赖图](#n90-a-完整实施任务-dag)保留原编号，展开后无环。 |
| CAORS-006 | **Research** | 复用 JOB-008 与扩展 benchmark；核验原始数据及必要补测 |
| CAORS-007 | **Verification** | 将原任务和依赖图一同归档，后续条件保留在[活动计划](../../plans/caors/implementation-plan.md)。 |
| CAORS-008 | **Implementation** | 已按 CNP 迁移公共声明与调用点。[升级指南](../../guides/upgrade-from-v0-12.md)列出定制点、错误与 ABI 要求。value_builder 为借用同一临时资源的编辑器工厂。独立安装及共享库验证与 241、255 共享。 |

## M1 Platform
契约：CPB、CMB/DPM/TGT/TST/CI（见 [Platform & Build](../../design/platform-build.md)）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-010 | **Implementation** | CaorsBuild 已覆盖语言与平台探测、警告、链接、依赖缓存及测试属性。新增[独立 C/C++ 消费者](../../../tests/cmake/toolchain_consumer/CMakeLists.txt)检查最终链接，远端结果按提交记录。 |
| CAORS-011 | **Implementation** | 已实现[只读环境查询](../../../src/caors/platform/environment.cpp)，名称与返回值遵守 UTF-8 契约。012–014 分别核对编码、独立副本和浏览器边界。 |
| CAORS-012 | **Implementation** | 将严格 UTF-8 校验移到内部 base 层供平台、Core 与序列化共用。Windows 使用宽字符 API，验证长值、补充平面码点及非法代理项，见[环境测试](../../../tests/platform/system/environment_test.cpp)。 |
| CAORS-013 | **Verification** | 已在 MSVC 运行[读取测试](../../../tests/platform/system/environment_test.cpp)，覆盖缺失、空值、独立副本、Unicode、非法名称及编码。 |
| CAORS-014 | **Research** | 已在 [Chrome 宿主测试](../../../tests/web/browser_smoke.cpp)验证虚拟进程环境，URL 和本地存储同名值不进入读取结果。 |
| CAORS-015 | **Implementation** | 已复用 build_info 提供[受控构建配置](../../reference/platform.md#跨模块构建配置)，在真实插件入口逐字段注入差异并核验长度。配置相同仍须验证运行时身份及领域依赖。 |
| CAORS-016 | **Implementation** | AUTO 已区分宿主未指定与显式 OFF，本机 MSVC 以共享和静态两种模式运行独立消费者。Web 复验静态。Android 工具链按手动专项验收，不承诺设备运行。 |
| CAORS-017 | **Implementation** | 已将[公共缓存函数](../../../cmake/caors_dependency_cache.cmake)与项目选项分开，保留锁、摘要及 staging。已有目标优先核验，缺失时显式选择 PACKAGE 或 SOURCE。已验证源码和独立安装宿主、离线与冲突，见[第三方依赖](../../guides/third-party-dependencies.md)。宿主工具与目标库的交叉编译门禁另见 022。 |
| CAORS-018 | **Verification** | 复用 caors_glm 和 math/config.h。源码和安装配置共享[外部 GLM 检查](../../../cmake/caors_glm.cmake)。已验证父目标优先、包缺失目标及显式左手坐标系拒绝，跨模块布局还须结合数学验收。 |
| CAORS-019 | **Verification** | 复用[双插件加载测试](../../../tests/meta/plugin_identity/plugin_identity_test.cpp)与[私有类型绑定](../../../tests/meta/plugin_identity/private_types.cpp)，MSVC 正反加载顺序、首次绑定、迟绑定冲突及重新加载通过。数学类型 GUID 与 GLM 配置另见 018。 |
| CAORS-020 | **Verification** | 已在[浏览器测试](../../../tests/web/browser_smoke.cpp)验证宿主限次推进、超时预算、关闭后兑现与协程恢复；同步回调开始后须主动返回，预算仅限制继续领取。 |
| CAORS-021 | **Implementation** | Windows 禁用异常调用方与 Web 整库及调用方均通过[正常、拒绝与取消](../../../tests/no_exceptions/main.cpp)和[致命独立进程](../../../tests/no_exceptions/check-fatal.cmake)测试。Linux 整库检查使用构建契约专项。 |
| CAORS-022 | **Verification** | 已复验纯 CMake 源码与安装消费、重复加载、混用拒绝、父目标、包模式和离线缓存。交叉编译及最终链接与 250–256 共用[构建证据](../2026-12-15-foundation-acceptance.md)。 |

## M2 Memory
契约：CBS/CBE/CAI01–02/06–07（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-030 | **Verification** | 已完成本地验收。资源传递、释放参数和零字节见原有 allocator/block 测试，补充[复制与移动传播](../../../tests/memory/allocator/propagation_test.cpp)、DLL 边界及无异常调用方。 |
| CAORS-031 | **Verification** | 已完成本地验收。[缓冲测试](../../../tests/core/byte_buffer/byte_buffer_test.cpp)覆盖自身追加、别名隔离、切片边界、资源寿命及扩容失败，另验证 DLL 冻结与宿主释放。 |
| CAORS-032 | **Implementation** | 已实现[可选预算缓冲](../../reference/core.md#按容量限制字节缓冲)，析构与移动赋值先释放底层块再归还额度，普通 memory_block 不变。 |
| CAORS-033 | **Implementation** | 复用共享所有权，补充非空嵌套切片单次计费、最后释放及空切片不保活的[回归测试](../../../tests/core/byte_buffer/byte_buffer_test.cpp)。 |
| CAORS-034 | **Implementation** | 已实现扩容和冻结复制峰值检查、拒绝与分配失败回滚，支持 try_reserve 后重试。 |
| CAORS-035 | **Implementation** | 已实现[固定容量写入器](../../reference/core.md#固定容量的受控写入)，独占写入、可选预算与共享交付独立于普通缓冲的可写别名机制。 |
| CAORS-036 | **Implementation** | 已覆盖完成长度、未完成、失败与取消。[模拟后端测试](../../../tests/async/runtime/write_completion_test.cpp)区分撤回等待和后端终态。真实 IO 后端接入时仍须验证指针寿命，阻塞对应后端验收。 |
| CAORS-037 | **Research** | [控制块准备时机](../../design/byte-storage.md#共享控制块的准备时机)研究选择创建时准备，完成时只转移共享所有权。 |
| CAORS-038 | **Implementation** | 已实现[动态限额](../../reference/memory.md#字节预算)，降额保留已有凭证，统一同步申请、归还和调整。 |
| CAORS-039 | **Implementation** | 已实现一致快照，保留独立查询。边界与并发验证见[预算测试](../../../tests/memory/budget/memory_budget_test.cpp)。 |
| CAORS-040 | **Implementation** | 已实现[有界 FIFO](../../reference/tasks.md#异步字节预算)，独立限制挂起数，复用执行器续体许可，分别验证名额耗尽和许可不足。 |
| CAORS-041 | **Implementation** | 已完成固定额度联合验收。复用 Scope、Permit 和 task，通过[单消费者外部完成](../../../tests/async/runtime/outcome_test.cpp)移交凭证，关闭后仍兑现原许可。 |
| CAORS-042 | **Implementation** | 已实现锁内确定终态、锁外投递。[预算等待测试](../../../tests/async/runtime/budget_test.cpp)覆盖授予、撤回与关闭竞争、执行器排空和未领取额度归还。 |
| CAORS-043 | **Verification** | [预算测试](../../../tests/memory/budget/memory_budget_test.cpp)组合现有凭证，覆盖逐项拒绝与回滚、零额度和并发反向申请。未增加公共多预算接口。 |
| CAORS-044 | **Research** | [计费边界研究](../../design/byte-storage.md#预算资源的计费边界)建议保留显式容量计费。需要上游资源域约束时再评估包装器，不阻塞本轮验收。 |
| CAORS-045 | **Verification** | [本地综合验收](../2026-12-14-buffer-budget.md)覆盖缓冲计费、降额后释放、等待竞争、额度移交及未领取归还。平台结果见[集中验收](../2026-12-15-foundation-acceptance.md)，真实后端由接入方验证。 |

## M3 Core
契约：CCE/CAI03–05（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-050 | **Implementation** | 仓内迁移已完成。[状态测试](../../../tests/error/status_test.cpp)验证零值、非零值和禁用 bool。Meta 构建器的同名查询为独立接口。真实下游调用由对应项目验收。 |
| CAORS-051 | **Verification** | 已验证[擦除存储](../../../tests/core/foundation_storage/erased_storage_test.cpp)的布局拒绝、搬迁、堆地址保持、构造异常及分配失败保留原值。模块寿命见 061。 |
| CAORS-052 | **Verification** | 已验证[独占对象](../../../tests/core/foundation_storage/storage_test.cpp)的对齐、不可移动对象、多继承、非虚析构、赋值与异常回收。模块寿命见 061。 |
| CAORS-053 | **Verification** | 已验证普通及 noexcept 回调的构造约束、引用与只移动参数，复用[空调用子进程](../../../tests/config/check-fatal.cmake)检查终止诊断。 |
| CAORS-054 | **Verification** | 已验证稳定句柄并发调用，目标用原子计数同步，所有调用返回后再释放。不承诺任意可变目标并发安全。 |
| CAORS-055 | **Implementation** | 已实现[拥有型诊断报告](../../reference/error.md#跨模块诊断报告)，固定条目与文本预算，复用 result 的自定义错误分支。 |
| CAORS-056 | **Implementation** | 采集分类显示名、数值和消息。重名分类仍按原身份区分，报告不持有分类指针。 |
| CAORS-057 | **Implementation** | 已实现只引用已有条目的父索引、完整 UTF-8 码点截断及信息缺失标志。 |
| CAORS-058 | **Implementation** | 已覆盖[格式化分配失败、原因链与容量耗尽](../../../tests/error/diagnostic_report_test.cpp)，报告本身使用内联存储，保留原错误。 |
| CAORS-059 | **Verification** | 已验证[插件卸载后读取快照](../../../tests/platform/callback_lifetime/host.cpp)，借用分类仅在加载期间使用。 |
| CAORS-060 | **Verification** | 复用[分类测试](../../../tests/error/category_test.cpp)，另在加载模块中验证外部分类往返和 ok/failed 查询。 |
| CAORS-061 | **Verification** | 共享运行时下由插件构造擦除对象和独占对象，宿主释放并核对资源余额及析构次数，随后排空回调再卸载。 |
| CAORS-062 | **Research** | 已完成[代码寿命附件边界研究](../../design/core-error-lifetime.md#代码寿命附件的适用边界)，保留宿主显式持有，不引入通用令牌。 |
| CAORS-063 | **Integration** | 由[独立安装消费者](../../../tests/installed_package/components/core.cpp)验证错误查询及自定义报告，结合 059–061 验证跨模块寿命。下游 Shader 和 Asset 语义在对应项目接入时验证，不阻塞本库独立消费。 |

## M4 Async
契约：CAE/CAI20–24（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-070 | **Verification** | 复用[运行时测试](../../../tests/async/runtime/runtime_test.cpp)验证关闭与新接纳、外部完成与汇合竞争，区分活动数与已排空。 |
| CAORS-071 | **Verification** | [帧资源测试](../../../tests/async/runtime/frame_resource_test.cpp)覆盖惰性任务、参数移动异常、显式资源、过对齐及工作线程释放。 |
| CAORS-072 | **Verification** | 已验证深层同域返回共用工作项，保留分段对称转移，不承诺固定段长。 |
| CAORS-073 | **Verification** | [续体排空测试](../../../tests/async/runtime/continuation_drain_test.cpp)验证队列满、关闭后兑现、原执行器恢复和一次通知，结合串行执行器测试核验双层预留。 |
| CAORS-074 | **Verification** | 已验证祖先关闭后拒绝接纳、子作用域取消和终态排空。组合撤回后外部生产者仍计入祖先。 |
| CAORS-075 | **Verification** | 帧与观察状态独立。已验证未提交任务归还资源、结果保留期间先释放执行帧。 |
| CAORS-076 | **Verification** | 已验证启动前取消先销毁帧再报告完成，撤回等待不提前结束外部生产者。设备实际清理仍由接入方确认。 |
| CAORS-077 | **Verification** | [历史观察测试](../../../tests/async/runtime/when_test.cpp)在运行时销毁后读取结果，验证最后一个句柄释放后 PMR 余额归零。 |
| CAORS-078 | **Implementation** | 新增[定时结果入口](../../reference/tasks.md#睡眠与超时)，覆盖正常取消、超时后实际清理和定时接纳失败，见 021。 |
| CAORS-079 | **Implementation** | 已实现[非抛出观察](../../reference/tasks.md#非抛出观察)，同步读取与协程等待分别验证，保留业务结果层。 |
| CAORS-080 | **Implementation** | 保留 submit_error，定时和续体接纳失败通过 operation_failure 的 submission 传递，终态与业务结果不展开。 |
| CAORS-081 | **Implementation** | 已实现动态同类共享操作 when_all，输入快照、空集合和重复位置见[组合测试](../../../tests/async/runtime/when_test.cpp)。 |
| CAORS-082 | **Implementation** | 已实现动态 when_any，空集合返回 invalid，已就绪时选择最低下标，并发通知由唯一胜者决定。 |
| CAORS-083 | **Implementation** | 已验证组合撤回不取消生产者、并发终态仅恢复一次，容量不足与跨运行时以结果返回。 |
| CAORS-084 | **Implementation** | 已实现 [make_unique_completion](../../reference/tasks.md#外部完成通知)，与共享交付复用完成状态和生产端。 |
| CAORS-085 | **Implementation** | 已验证只移动的观察权与额度凭证单次交付，撤回或丢弃观察不会取消生产者。 |
| CAORS-086 | **Implementation** | 已验证后端在撤回后持有写入器至实际终态、无人领取时归还额度，以及生产端析构兜底取消。真实设备停止条件由接入方验证。 |
| CAORS-087 | **Verification** | 已完成本地竞争验证。复用[续体排空](../../../tests/async/runtime/continuation_drain_test.cpp)，补充[终态竞争与未领取归还](../../../tests/async/runtime/outcome_test.cpp)。 |
| CAORS-088 | **Implementation** | 已用[后端写入测试](../../../tests/async/runtime/write_completion_test.cpp)及组合撤回测试区分生产者终态和观察者退出。真实设备接入时再验证设备相关寿命。 |
| CAORS-089 | **Research** | [异构观察研究](../../design/async.md)保留既有 join 组合，动态共享操作先采用同类型集合。 |
| CAORS-090 | **Implementation** | 已与 105 共用[作用域提交](../../reference/jobs.md#作用域持有的作业)，验证祖先容量拒绝、取消传播、清理与汇合顺序。 |
| CAORS-091 | **Verification** | 复验[固定与增长容量、关闭及兑现](../../../tests/execution/manual_executor/manual_executor_test.cpp)、[定时器](../../../tests/async/runtime/timer_test.cpp)和[续体排空](../../../tests/async/runtime/continuation_drain_test.cpp)。无异常运行与 021、254 共用[证据](../2026-12-15-foundation-acceptance.md)。 |

## M5 Jobs
契约：CJI/CAI08–13/24（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-100 | **Integration** | JOB-000–009 见[历史验收](../../records/2026-12-12-jobs-platform-acceptance.md)。B–F 共 25 项已按[逐项复验记录](../../records/2026-12-15-jobs-verification.md)完成本地验证。固定发布版本另按 250–258 验收。 |
| CAORS-101 | **Implementation** | 已实现可选 cancel_remaining，默认继续独立分支。已验证调度器观察失败后停止领取、子图失败传播、在途协作取消和不同运行隔离，见[调度测试](../../../tests/jobs/scheduler/manual_drive_test.cpp)。 |
| CAORS-102 | **Implementation** | 已增加 [try_await_job](../../reference/jobs.md)，作用域接纳失败及撤回不取消已提交图。[手动调度回归](../../../tests/jobs/scheduler/manual_drive_test.cpp)与无异常调用方验证 full 及实际终态。 |
| CAORS-103 | **Implementation** | 已核验[节点临时空间](../../../tests/jobs/scheduler/scheduler_test.cpp)的嵌套回滚及多 worker 隔离、[子图容量](../../../tests/jobs/scheduler/joined_test.cpp)与[接纳回收](../../../tests/jobs/admission/allocation_test.cpp)，禁异常不注入 bad_alloc。 |
| CAORS-104 | **Implementation** | 新增[节点级观测](../../reference/jobs.md#节点观测)，可选执行或附加依赖和排队计时，默认关闭。与 193 共用基准和验收。 |
| CAORS-105 | **Implementation** | 已与 090 一同实现。Jobs 只接收取消令牌和清理通知，Integration 负责作用域。已验证拒绝回滚、立即完成、参数与回调释放、未消费投递独立排空。 |
| CAORS-106 | **Integration** | 已在[组件消费者](../../../tests/installed_package/components/async_jobs.cpp)验证独立 ECS 型两帧绑定、尾部分片、必需执行域及作用域。真实 ECS 验收留给 Gneiss。 |
| CAORS-107 | **Integration** | 已在[组件消费者](../../../tests/installed_package/components/async_jobs.cpp)验证 CPU 录制图、只移动回调、失败不发布及复用成功。真实录制验收留给 Granit。 |

## M6 Data
契约：CDI37–76（正式设计契约）；CAI14–19 是上游审计主题编号，不是实施任务编号，也不单独表示实现缺口或 Release Gate。

| 正式契约范围 | 原任务入口 | 覆盖边界 |
|---|---|---|
| CDI37–45 · Identified Sequence / Anchor | 121–124 | 基础身份与地址稳定性、Anchor 解析、移动最终下标、缺失及自引用拒绝；Gneiss 负责作者冲突处理。 |
| CDI46–53 · Data Path / Meta Path / Value Ref | 125–127 | 结构化持久路径、Native 当前注册代解析、Getter 拥有/借用语义；Value Ref 不持久化。 |
| CDI54 · 显式 Schema Migration / Patch Batch 保证 | 132、136、137 | Patch Batch 不自动承诺强保证；显式迁移映射及候选失败不改变输入。 |
| CDI55–59 · Canonical Profile / Schema Fingerprint | 120、128–130 | 逻辑相等、版本化 Profile、逻辑 Schema 规范化；与进程内 Value Hash、领域 Build Key 分离。 |
| CDI60–64 · Hash Sink / 资源限制 / Benchmark | 128、131–133 | CAORS-128/132 覆盖当前版本必需限制；131/133 仅研究 Hash Sink、增量编码及性能，不自动成为 Release Gate。 |
| CDI65–68 · Stable Type Identity / Reference Scan | 134、135 | 强类型持久类型身份；复合地址使用 Record/Codec；Unsupported Scan 不等于无引用。 |
| CDI69–75 · Schema / Data / Path Migration | 134、136–138 | 显式相邻版本链、路径映射、回调代码寿命及 Detached Schema Consumer。 |
| CDI76 · Prefab Override Migration | Gneiss 领域任务 | 完整 Prefab Override Migration 归 Gneiss；Caors 仅提供通用 Data/Path Migration，不接管领域语义。 |

CAI14–19 的来源映射见本文「上游审计主题索引」。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-120 | **Verification** | 复验[逻辑相等与哈希](../../../tests/data/value/value_test.cpp)、[UTF-8 与构建资源寿命](../../../tests/data/value/builder_numeric_test.cpp)和不可变载荷共享。进程内哈希不作为持久摘要。 |
| CAORS-121 | **Verification** | 已在[序列测试](../../../tests/data/value/patch_test.cpp)验证身份与顺序分离、重排地址、跨资源复制、逐点插入失败回滚及重试。 |
| CAORS-122 | **Implementation** | 已实现[身份序列锚点](../../reference/data.md#身份序列锚点)，按当前值解析首尾和指定元素前后位置。 |
| CAORS-123 | **Implementation** | 生成既有 sequence_insert 与 sequence_move 操作。已验证排除源后双向移动、相邻不变及逆补丁恢复。 |
| CAORS-124 | **Implementation** | 拒绝缺失、自引用、nil 参照、首尾多余身份和位置序列混用，未引入自动回退。 |
| CAORS-125 | **Implementation** | 已实现[持久逻辑路径](../../reference/data.md#持久逻辑路径)，[自描述格式复验](../../../tests/serialization/value/path_codec_test.cpp)覆盖步骤、逻辑名、严格键、完整标记、未知格式及 wasm32 下标范围。 |
| CAORS-126 | **Implementation** | 已复验[原生路径](../../../tests/meta/value/value_path_test.cpp)。逻辑字段往返后按当前注册代解析，拒绝旧代读、写与可写定位。 |
| CAORS-127 | **Verification** | 已复验临时 getter 保活、借用授予、只读限制和 setter 拒绝。原生位置不保证领域事务。 |
| CAORS-128 | **Verification** | 已审计[格式用途和预算](../../reference/serialization.md#格式用途和预算)，[双向用例](../../../tests/serialization/value/format_limits_test.cpp)覆盖自描述输入与输出字节、深度、节点、集合、字符串和二进制。未提供总分配或 CPU 硬上限。 |
| CAORS-129 | **Implementation** | 已实现[规范编码 v1](../../reference/serialization.md#规范编码-v1)，复用自描述 MessagePack。固定浮点、严格键、身份与 Tag 语义，按逻辑图计算带域的 SHA-256。 |
| CAORS-130 | **Implementation** | 已补[固定向量](../../../tests/serialization/value/canonical_test.cpp)，覆盖递归、重编号、不可达、同版本摘要变化及约束。Windows 和 Web 复用同一测试源。 |
| CAORS-131 | **Research** | Research：依据 CDI60 / CAI16 评估是否需要独立持久 Hash Sink 或增量编码；先测量现有 Writer/Codec 与 Canonical Profile 的实际需求，不默认新增 API、格式或 Release Gate。 |
| CAORS-132 | **Implementation** | 已复验[候选、逆序和失败重试](../../../tests/data/value/patch_test.cpp)，新增独立输出操作数上限。结构工作量不计 CPU 时间、分配和载荷字节，见[边界](../../reference/data.md#差异输出预算)。 |
| CAORS-133 | **Research** | Benchmark |
| CAORS-134 | **Implementation** | 已实现[持久类型身份](../../reference/meta.md#持久类型身份)、登记映射和 GUID 标量 Codec。保留声明和历史字段布局。[验证](../../../tests/serialization/value/plan_guid_test.cpp)覆盖显式转换、大小对齐、散列、重命名、冲突和跨代重绑。 |
| CAORS-135 | **Implementation** | 已补[引用位置](../../reference/serialization.md#引用位置与迁移)和复合地址测试。保留显式委托、预算、环、重复与未加载报告，未声明扫描契约返回 unsupported。 |
| CAORS-136 | **Verification** | 已审计线性相邻链和回调寿命。快照文档 v1 与[逻辑指纹](../../reference/serialization.md#规范编码-v1)分别维护。 |
| CAORS-137 | **Implementation** | 已补回调代码保活和非空路径误映射根的拒绝，复验[拆分转换、改名删除、缺步、扩展字段及失败保留输入](../../../tests/serialization/value/record_migration_test.cpp)。 |
| CAORS-138 | **Integration** | [独立安装消费者](../../../tests/installed_package/consumer/stable_type_id.cpp)已验证跨进程、注册代拒绝、显式根及脱离计划的契约。保留[共享库卸载验证](../../../tests/serialization/plugin_lifetime/host.cpp)。实际 Editor 和 Prefab 集成由 Gneiss 验收。 |

## M7 Logger
契约：CDL（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-150 | **Verification** | 已核对同步 logger、trace_sink、counter 独立入口，日志协议见[职责与用法](../../reference/diagnostics.md)。 |
| CAORS-151 | **Implementation** | 已扩展 log_message、log_record 的上下文、来源、结果快照、频道和入口序号。布局变化要求共同重编译。 |
| CAORS-152 | **Implementation** | 已提供 consteval 静态 log_emitter，保留宿主同步 logger。 |
| CAORS-153 | **Implementation** | 已提供拥有频道名的 bound_logger，单次发射锁定指定弱绑定。 |
| CAORS-154 | **Implementation** | 默认弱绑定存于共享 Runtime。跨库验证见[宿主用例](../../../tests/platform/callback_lifetime/host.cpp)，静态副本不保证唯一。 |
| CAORS-155 | **Implementation** | 显式绑定在默认替换时保持原目标，旧路由关闭后停止接纳。 |
| CAORS-156 | **Implementation** | 已按点分段最长前缀筛选，频道独立于类别。 |
| CAORS-157 | **Implementation** | 保留 debug、info、warning、error 四级。日志不承担业务失败通知。 |
| CAORS-158 | **Verification** | [同步与路由测试](../../../tests/diagnostics/logger/logger_test.cpp)复验禁用、延迟格式化和异常隔离。 |
| CAORS-159 | **Implementation** | 已提供显式传递的 log_context，无隐式异步传播。 |
| CAORS-160 | **Implementation** | 固定槽复制所有文本及错误类别名和值，插件卸载后由宿主读取。 |
| CAORS-161 | **Verification** | 已验证预分配、零字节槽、写入竞争与槽满，回调期间保留队首。 |
| CAORS-162 | **Implementation** | 默认整条丢弃，显式 truncate_utf8 保留完整码点，按记录和总数报告截断。 |
| CAORS-163 | **Implementation** | 已区分竞争、满载、超长、非法正文、关闭及水位耗尽，丢弃和回调失败分别计数。 |
| CAORS-164 | **Verification** | 已复验同步交付、异常后继续和递归丢弃。 |
| CAORS-165 | **Verification** | 已复验单消费者锁外交付，入口批次内保留在途队首。 |
| CAORS-166 | **Research** | 后台可选 |
| CAORS-167 | **Implementation** | flush 返回接纳水位，flushed 检查连续回调终态，无落盘承诺。 |
| CAORS-168 | **Implementation** | 路由关闭停止接纳，宿主轮询在途回调，缓冲 close 后按最终水位 drain。 |
| CAORS-169 | **Verification** | 已复验跨入口同接收端重入、间接递归和回调异常。 |
| CAORS-170 | **Verification** | 保留静止期借用规则，补充在途路由保活和真实共享库卸载后的错误快照读取。 |
| CAORS-171 | **Research** | Benchmark |
| CAORS-172 | **Verification** | [日志验证入口](../../reference/diagnostics.md#缓冲与关闭)覆盖静态与绑定接口、替换、固定缓冲、关闭水位及 DLL。跨平台矩阵和[热路径测量](../../../benchmarks/foundation_bench.cpp)按实际批次记录。 |

## M8 Trace
契约：CTM（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-180 | **Verification** | 已复验同线程完整区间和接收端重入。 |
| CAORS-181 | **Verification** | 已核对空接收端跳过读钟及异常展开。 |
| CAORS-182 | **Implementation** | 已增加跨线程逻辑区间，区分执行时间，见[捕获约定](../../reference/diagnostics.md#有界捕获与逻辑区间)。 |
| CAORS-183 | **Implementation** | 已实现零持续时间的 instant 事件。 |
| CAORS-184 | **Implementation** | 已提供 trace_context，显式传递 trace、span、parent。 |
| CAORS-185 | **Implementation** | 独立可选 correlation，不要求所有日志属于 Trace。 |
| CAORS-186 | **Implementation** | 已预分配独立 trace_buffer，满载、名称过长和竞争拒绝计数。 |
| CAORS-187 | **Implementation** | 同一 Runtime 的捕获身份不复用。旧凭据无法结束新会话。 |
| CAORS-188 | **Implementation** | 已验证跨起点裁剪、结束时不完整标记和迟到拒绝。 |
| CAORS-189 | **Verification** | 复验[单调计数、饱和与并发采样](../../../tests/diagnostics/counter/counter_test.cpp)，无全局快照承诺。 |
| CAORS-190 | **Implementation** | 已把 memory_statistics 采样到独立 gauge、peak，核验下降和峰值保留。未引入全局注册表。 |
| CAORS-191 | **Verification** | 沿用工作项观察器和 execution_trace，复验嵌套及执行器切换。 |
| CAORS-192 | **Implementation** | [协程测试](../../../tests/diagnostics/trace/trace_test.cpp)验证挂起点前后两个执行切片，逻辑区间单独覆盖挂起。 |
| CAORS-193 | **Implementation** | 与 104 共用 job_observer、job_trace 和[组件消费者](../../../tests/installed_package/components/jobs_diagnostics.cpp)。工作项与节点分别计时。 |
| CAORS-194 | **Verification** | 修复跨重置存活基线丢失。各字段独立采样，仅覆盖经本资源的请求，详见[内存参考](../../reference/memory.md)。 |
| CAORS-195 | **Implementation** | 新增[显式分配事件追踪](../../reference/diagnostics.md#内存观测)，与日志共用单一可选观察器，默认关闭。 |
| CAORS-196 | **Implementation** | 新增调用方定容的存活记录快照，锁内复制文本，报告容量不足及截断。 |
| CAORS-197 | **Research** | 检索现有 Export，并评估 CTM18 轻量静态 Tracer 入口的实际必要性；明确拥有记录、格式及有界输出，确认差距后再分类实施；不冻结公共 API或外部依赖。 |
| CAORS-198 | **Research** | 检索外部 profiler adapter；明确可选集成及寿命，先验证实际需求，不冻结第三方依赖 |
| CAORS-199 | **Research** | Benchmark |
| CAORS-200 | **Verification** | 已复验 Zone、Span、Instant、捕获代、迟到事件、有界缓冲、Counter/Gauge/Peak 和拥有型泄漏报告。180–196 共用[本地集成记录](../../records/2026-12-15-foundation-integration.md#诊断集成)，不包含外部分析器。 |

## M9 Math
契约：CMA（阶段级映射）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-210 | **Verification** | 已验证 GLM 配置、公开类型、右手系与列向量约定，详见[配置测试](../../../tests/math/basic/glm_contract_test.cpp)。ABI 由 219 验证。 |
| CAORS-211 | **Verification** | 已复验 TRS、仿射逆、法线逆转置、反射、剪切、极小尺度与分解重组，见[数学测试](../../../tests/math/basic/math_test.cpp)。 |
| CAORS-212 | **Implementation** | 已增加 [rotation_equivalent](../../reference/math.md)，归一化后比较最短弦长。保留分量比较，覆盖正负、极值、非有限与容差边界。 |
| CAORS-213 | **Implementation** | [反向透视测试](../../../tests/math/basic/checked_projection_test.cpp)覆盖有限与无限远、左右手系、零到一深度和非法输入。GPU 状态由 Granit 验收。 |
| CAORS-214 | **Verification** | 已核对空盒与退化盒、仿射八角点、奇异矩阵。try_transform_aabb 拒绝投影、非有限输入和溢出。 |
| CAORS-215 | **Implementation** | 已验证六平面保守分类，反向深度入口按几何距离命名近远面。[视锥测试](../../../tests/math/basic/checked_projection_test.cpp)覆盖双手系与无限远零法线。 |
| CAORS-216 | **Verification** | 已通过[注册测试](../../../tests/math/meta/registration_test.cpp)验证固定稳定身份、跨代隔离、属性和冲突。安装后复验 math_meta。 |
| CAORS-217 | **Verification** | 已核对[版本 1 记录](../../../tests/serialization/math/math_record_test.cpp)字段与列序以及 JSON、MessagePack 往返。安装后复验 math_serialization。 |
| CAORS-218 | **Research** | Research：按 CMA19/45–47 评估 Compact Affine、SIMD、批量数学优化及 Double Precision 的实际需求与 Benchmark；不强制 Double Precision World，不默认改变公开类型布局，不自动增加 Release Gate。 |
| CAORS-219 | **Integration** | [独立消费者](../../../tests/installed_package/math_identity_component/game.cpp)核对编译配置、GLM 版本与裁剪约定，拒绝长度及手系冲突。按 CPU 布局跨库传递 TRS 并返回矩阵。GPU 布局归 Granit。 |
| CAORS-220 | **Integration** | 独立安装与迁移后复验变换、逆矩阵、受检分解、剪切拒绝和旋转等价。Gneiss 负责层级、Keep World 与刚体约束。 |
| CAORS-221 | **Integration** | [独立姿态消费者](../../../tests/installed_package/math_component/math.cpp)按受检分解和单位缩放区分刚体位姿，拒绝可逆的剪切、镜像与非单位缩放。JPH 转换、形状和模拟由 Gneiss 验收。 |

## M10 Consumers
契约：CAC/CIP（阶段级映射）。

CAORS-230–241 在 Caors 阶段以独立消费者及真实公共 API/Target 验收自身契约；真实 Granit/Gneiss 集成由对应项目阶段执行并引用原 ID，不作为 Caors 发布的循环前置。不得以替身测试宣称真实下游集成通过；上游缺陷返回 Caors 修复、复验并重新固定版本。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-230 | **Integration** | 独立 [Core](../../../tests/installed_package/components/core.cpp)、[Memory](../../../tests/installed_package/components/memory.cpp) 和 [Identity](../../../tests/installed_package/components/identity.cpp) 消费者覆盖组件依赖、错误、所有权、预算和身份。 |
| CAORS-231 | **Integration** | [传输源](../../../tests/installed_package/consumer/coroutine.cpp)验证写入器、切片及预算在最后一次读取后归还，后续完成信号独立。设备端上传与映射由 Granit 验收。 |
| CAORS-232 | **Integration** | [录制图](../../../tests/installed_package/components/async_jobs.cpp)复用实际 Jobs 绑定与执行器，失败不发布，成功后核对汇合。 |
| CAORS-233 | **Integration** | 独立 Core、Diagnostics、[内存诊断](../../../tests/installed_package/components/memory_diagnostics.cpp)与[作业诊断](../../../tests/installed_package/components/jobs_diagnostics.cpp)验证报告、日志、追踪与指标。代码寿命见插件宿主。 |
| CAORS-234 | **Integration** | [数学消费者](../../../tests/installed_package/math_component/math.cpp)核对深度、投影和包围盒分类。另有独立数学身份、注册和记录组件。GPU 布局由 Granit 验收。 |
| CAORS-235 | **Integration** | [异步读取](../../../tests/installed_package/consumer/coroutine.cpp)区分取消等待与生产者停止写入，验证预算寿命。平台能力由[平台组件](../../../tests/installed_package/components/platform.cpp)验证。真实 IO 接入由 Gneiss 验收。 |
| CAORS-236 | **Integration** | [数据组件](../../../tests/installed_package/components/data.cpp)、[身份进程](../../../tests/installed_package/consumer/stable_type_id.cpp)与[存档工具](../../../tests/installed_package/save_inspector/inspect.cpp)覆盖补丁、稳定身份、编解码和迁移。 |
| CAORS-237 | **Integration** | [组件列消费者](../../../tests/installed_package/components/async_jobs.cpp)迁移 erased_storage 后复用分片任务并验证两帧结果。实际 ECS 结构事务由 Gneiss 验收。 |
| CAORS-238 | **Integration** | 独立数据与 Meta 组件验证序列锚点、身份路径及补丁。稳定身份消费者脱离注册代后校验数据。Prefab 覆盖和实例事务由 Gneiss 验收。 |
| CAORS-239 | **Integration** | [编辑消费者](../../../tests/installed_package/components/meta.cpp)拒绝跨注册代写入。[跨进程消费者](../../../tests/installed_package/consumer/stable_type_id.cpp)保留独立 Schema，Plan 隔离外部注册代。 |
| CAORS-240 | **Integration** | [姿态消费者](../../../tests/installed_package/math_component/math.cpp)核对单位缩放、正负四元数、矩阵逆和世界包围盒。物理引擎及刚体绑定由 Gneiss 验收。 |
| CAORS-241 | **Integration** | 本机 MSVC 共享 Debug 使用迁移前缀单独配置 tests/installed_package，32/32 通过。命名空间变更及发布候选须重新验证。实际三项目集成由下游分别补证。 |

## M11 Release
契约：CPB/CIP、CMB/DPM/TGT/PKG/TST/CI/EVD（见 [Platform & Build](../../design/platform-build.md)）。

| Task | 工作类型 | 范围 |
|---|---|---|
| CAORS-250 | **Release** | PKG01–02/07–09：实现并验收独立纯 CMake CaorsBuild 安装、SDK/Runtime 交付闭包、可重定位导出及普通/离线源码包适用范围；不要求五个独立归档。 在离线源码构建后独立安装纯 CMake 模块，分别解压并迁移 SDK 和动态运行时。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |
| CAORS-251 | **Release** | PKG11/TGT03/08–12：独立源码及安装消费者、移动安装前缀、静态最终链接依赖、组件依赖、私有 Warning 不传播；CaorsBuild 消费不需要 C++ 编译器。 静态与动态独立工程均通过组件链接及迁移验证。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |
| CAORS-252 | **Release** | CPB/CMB10/TGT06：显式与 AUTO 链接选择、宿主覆盖、静态/共享实际消费者及 ABI。 已验证默认链接选择、宿主覆盖和两种显式模式。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |
| CAORS-253 | **Release** | PLT/CI03–07/PKG09：按声明平台验收 Native/Web，Node 与浏览器宿主分别验证；未执行必需配置不得通过。 已验证 Windows、Linux、单线程 Node 与浏览器以及迁移消费。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |
| CAORS-254 | **Release** | 无异常调用方检查已覆盖合法、可恢复及致命终止路径。Windows 和 Web 本地 2/2，Native 整库与最终源码验收见[专项入口](../../guides/ci.md#构建契约专项)。 GCC 与 Web 补验整库禁用异常。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |
| CAORS-255 | **Release** | CI04/TGT06/12：跨 DLL 身份、资源与代码寿命、适用 Sanitizer 及并发压力；共享019证据。 已复验动态插件卸载、共享运行时身份及并发压力。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |
| CAORS-256 | **Release** | 正式公共 API/Target 示例独立编译运行；不以示例通过替代领域契约验收。 以源码示例和独立安装工程分别验收。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |
| CAORS-257 | **Release** | 已编写[从 v0.12.0 升级到开发版](../../guides/upgrade-from-v0-12.md)，涵盖实际公共符号、组件目标、链接选择、行为及重新编译边界。 |
| CAORS-258 | **Release** | PKG03–06/10–12、EVD：固定源码与配置，核验实际分发许可证原文及 NOTICE、Manifest、文件与外部归档摘要、可重建及适用行为验收；必需门禁通过后才可交接，发布须授权。 已完成本地交付演练。正式标签及公开制品须在获得发布授权后单独验收。见[主线验收](../2026-12-15-foundation-acceptance.md#交付演练)。 |

实际目录共 178 项（以编号计数为准）；任务级 Hard Dependency、共享实施及 Release Gate 见 N9.0-A。

## N9.0-A 完整实施任务 DAG

本节是 CAORS-005 的当前任务依赖权威。它描述 178 项活动 CAORS 任务及 JOB 专项任务之间已确认的任务级关系；不新增任务编号，不把 M0–M11 阶段顺序解释为全局串行顺序。

### DAG 语义

- **Hard dependency（`A → B`）**：B 的实现或有效验收必须使用 A 已交付的能力；A 未满足时 B 不得关闭。除非下文明确说明，Hard dependency 不要求 A 所属整个阶段全部完成。
- **Coordination / shared evidence**：共享实现、测试设施或证据，不自动形成先后关系；各任务仍独立判定关闭条件。
- **Release gate**：版本交接前必须满足的集合条件；不阻止与该 Gate 无关的任务提前实施。
- 未列出 Hard predecessor 的任务，在通过 M0 的适用授权/基线门禁后可以并行；这不免除其自身契约、范围及验收。
- Research 任务默认不阻塞实现或发布。只有研究结论经用户确认后改变正式契约或任务范围时，才产生新的明确依赖。
- M0–M11 是领域分组，不是 `M0 → M1 → … → M11` 的硬依赖链。可并行工作由下表决定。

### 任务级拓扑概览（阶段间允许并行）

```mermaid
flowchart TD
  B0[CAORS-000 Baseline] --> B1[CAORS-001–005 Audit / Scope / DAG]
  B1 --> G[实施准入：基线 + 差距处置 + DAG]
  G --> P[Platform 010–022]
  G --> M[Memory 030–045]
  G --> C[Core 050–063]
  G --> A[Async 070–091]
  G --> J[Jobs 100–107 + JOB Verify]
  G --> D[Data / Meta 120–138]
  G --> L[Logging 150–172]
  G --> T[Trace / Metrics 180–200]
  G --> X[Math 210–221]
  P --> R[Release Gates 250–258]
  M --> R
  C --> R
  A --> R
  J --> R
  D --> R
  L --> R
  T --> R
  X --> R
  R --> H[Caors 交接：固定已验收版本]
```

图中 M1–M9 是可并行领域工作流；图只表达阶段级汇聚。实际任务级顺序以紧随其后的 Hard Dependency 表为准。M10 消费者为条件边，M11 为 Release Gate，不代表每个领域任务都必须依次执行。

### 全局启动与基线门禁

| 前置 | 后继 | 关系与含义 |
|---|---|---|
| CAORS-000 | CAORS-001～006 | Hard：先完成只读源码/工作区基线，再核对交付、契约、构建、处置、DAG 和研究输入。001～006 之间仅按各自具体需要排序。 |
| CAORS-002 | CAORS-004 | Hard：能力处置必须建立在契约到实现/测试映射之上。 |
| CAORS-002、004 | CAORS-005 | Hard：DAG 核验必须以契约覆盖及已确认处置为输入。 |
| CAORS-001～005 | CAORS-007 | Hard（按批次）：只有已有充分证据的任务才可归档；不要求所有 178 项一次性完成。 |
| CAORS-000、004、005 | 生产代码实施任务 | 全局实施准入：源码基线已知、差距已处置、任务依赖已明确。CAORS-003 的构建/测试基线用于对应验证，不是所有纯研究或不相关任务的统一阻塞项。 |
| CAORS-010、015～021（适用任务） | CAORS-022 | 公共 Platform / Build 综合验收必须覆盖对应构建、ABI、依赖、宿主及无异常能力；不把无关功能纳入。 |
| CAORS-000、004 | CAORS-008 | Hard：先完成符号/冲突审计及差距授权，再分批执行 Namespace Consolidation。 |

### 领域内 Hard Dependency

以下只列真正影响实施顺序的前置关系。未列出的同阶段任务不因此形成隐式串行依赖。

| 前置任务 | 后继任务 | 原因 |
|---|---|---|
| CAORS-011 | CAORS-013 | Environment 能力调查结论先于对应行为验收；若 011 确认无缺口，013 只验证已有能力。 |
| CAORS-030 | CAORS-032 | Budgeted Backing 复用并扩展现有 Memory Resource / Block 能力。 |
| CAORS-032 | CAORS-033、034 | Slice 与 Buffer 扩容的预算语义建立在 Budgeted Backing 上。 |
| CAORS-031、032 | CAORS-035 | 受控 Writer 必须与现有 Buffer / Backing 生命周期协调。 |
| CAORS-035 | CAORS-036 | Writer 的完成长度及发布规则依赖 Writer API。 |
| CAORS-038 | CAORS-039 | 可用额度快照依赖统一线性化的 Limit / Used 状态。 |
| CAORS-040、079、084～087 | CAORS-041 | 受控 Scope/Permit 及 unique delivery 依赖预算等待容量、非抛出交付及相关 completion 机制。 |
| CAORS-030～043（适用任务） | CAORS-045 | CBS/CBE 综合验收；Research 037/044 不自动成为 Gate。 |
| CAORS-050 | CAORS-060 | Error / Result API 迁移后，才能验收其调用回归。 |
| CAORS-055 | CAORS-056 | 拥有型 Diagnostic Report 先建立，再采集分类信息。 |
| CAORS-056 | CAORS-057 | Cause Chain 建立在已拥有的分类快照信息上。 |
| CAORS-057 | CAORS-058 | 报告容量与 Cause Chain 语义明确后，验证构造失败保护。 |
| CAORS-055～058 | CAORS-059 | DLL 卸载后的报告读取依赖拥有型 Report 完整能力。 |
| CAORS-051、052 | CAORS-061 | 跨模块资源寿命综合验收复用 Erased Storage / Owned Object 验收。 |
| CAORS-008、050、055～060 | CAORS-063 | 独立消费者验证 Namespace、Error/Result、Category 及 Report 公共契约；同时作为 CAORS-008 的消费者验收之一。 |
| CAORS-031、032、035 | CAORS-036 | Writer 发布不得暴露未初始化字节，依赖底层 Buffer / Backing 与 Writer。 |
| CAORS-074、088、Jobs 实际终态契约 | CAORS-090 | Scope-owned Job 接纳与清理依赖 Scope 及外部生产者终态。 |
| CAORS-090 | CAORS-105 | 共享 Scope-owned Job 实施；属于共享实现顺序，不重复实现 Scope 机制。 |
| CAORS-101～105（适用能力） | CAORS-106、107 | 独立 ECS / Recording 消费者使用正式 Jobs 语义；JOB 历史映射 CAORS-100 不替代这些能力。 |
| CAORS-120 | CAORS-128 | Reader/Writer 与格式审计必须基于已核验的逻辑 Value 种类及相等语义。 |
| CAORS-128 | CAORS-134 | 通用 Codec / Writer 基线先于 Stable Type ID 的持久 Codec 迁移；CAORS-000 已由全局实施准入覆盖。 |
| CAORS-121 | CAORS-122 | Stable Anchor 扩展依赖已核验的 Identified Sequence 元素身份及存储语义。 |
| CAORS-120、125 | CAORS-132 | Patch/Diff 的候选数据及结构化地址行为依赖 Value 与 Path 的正式语义。 |
| CAORS-125 | CAORS-135 | 复合引用扫描使用已定义的结构化 Data Path 表达；不依赖 Native Meta Path。 |
| CAORS-120、128 | CAORS-129 | Canonical Profile 依赖逻辑 Value 语义及现有 Codec / Writer 核验。 |
| CAORS-128、129 | CAORS-130 | 跨平台 Golden Vectors 和逻辑 Schema Canonicalization 依赖明确的 Profile 与 Codec。 |

| CAORS-122 | CAORS-123 | Anchor-based 移动依赖稳定 Anchor 解析。 |
| CAORS-122、123 | CAORS-124 | 缺失/自引用 Anchor 拒绝依赖 Anchor 及移动语义。 |
| CAORS-125 | CAORS-126 | Native 路径解析建立在结构化 Value Path 之上。 |
| CAORS-059、134、136 | CAORS-137 | Migration 回调及路径映射需拥有型生命周期、稳定类型身份及相邻版本迁移语义。 |
| CAORS-008、059、134～137 | CAORS-138 | Detached Schema / Plan Set Consumer 验收依赖 Namespace、Stable Type ID、迁移及代码寿命；同时作为 CAORS-008 的消费者验收之一。 |
| CAORS-056、151 | CAORS-160 | 拥有型结构化 Log Record 依赖分类快照及基础记录字段。 |
| CAORS-152 | CAORS-153、154 | Bound Logger 与默认 Route 依赖静态 Emitter / Logger 入口。 |
| CAORS-153、155、165、170（适用部分） | CAORS-168 | Route Replace / Close 必须覆盖在途 Lease、交付及跨模块回调寿命。 |
| CAORS-161 | CAORS-167 | Flush Watermark 建立在有界记录接纳及批次边界上。 |
| CAORS-150～170（必需能力） | CAORS-172 | Logger 综合验收；Research 166/171 不自动阻塞。 |
| CAORS-184、186 | CAORS-187 | Trace Capture Identity 依赖显式上下文及有界 Trace Buffer。 |
| CAORS-186、187 | CAORS-188 | 迟到事件策略依赖 Capture Generation 与 Buffer 边界。 |
| CAORS-180～196（必需能力） | CAORS-200 | Trace/Metrics 综合验收；Research 197～199 不自动阻塞。 |
| CAORS-104、CAORS-180～192 的适用观测能力 | CAORS-193 | Jobs Profiling 与 Trace 共享观测设施；共享实施/证据，不重复建框架。 |
| CAORS-216 | CAORS-217 | Math Record Codec 验收依赖固定的 Math Meta Registration。 |
| CAORS-210 | CAORS-219 | 公共 Math ABI 消费者验证依赖 Math 类型及 GLM 配置。 |
| CAORS-213 | CAORS-215 | Frustum 对 Reverse-Z / 无限远投影的分类依赖已确定的投影深度映射；不把 Granit Backend 深度状态引入 Caors。 |
| CAORS-211 | CAORS-220、221 | 下游所需 Affine/TRS 与受检转换契约先由 Caors 独立验证。 |

### 条件消费者依赖（按实际 Usage Requirements 选择）

以下不是无条件的全局 Hard Edge。CAORS-005 应根据独立消费者实际使用的能力选择适用前置；未使用的领域能力不阻塞该消费者。

| 能力前置（按实际消费） | 消费者任务 | 条件及范围 |
|---|---|---|
| CAORS-010、015～019、030、051～054、060～061（按实际消费） | CAORS-230 | 独立 GPU Core 消费者只等待其真实使用的 Foundation / ABI 契约。 |
| CAORS-030～036、038～045、017（按实际消费） | CAORS-231 | 独立 Transfer 消费者依赖内存、预算及依赖设施。 |
| CAORS-070～091、100～105（按实际消费） | CAORS-232 | Graph Callable 消费者依赖 Executor/Jobs 的真实调用契约。 |
| CAORS-055～060、150～172、180～200（按实际消费） | CAORS-233 | Diagnostics 消费者依赖对应诊断能力；不要求无关 Logger/Trace 功能先完成。 |
| CAORS-018、210～217（按实际消费） | CAORS-234 | Math Consumer 依赖 GLM 配置及正式数学契约。 |
| CAORS-010、012～014、020～021（按实际消费） | CAORS-235 | IO/VFS Consumer 仅依赖其使用的 Platform / Async 能力；实际 Gneiss IO/VFS 实现留在 Gneiss 阶段。 |
| CAORS-120～138（按实际消费） | CAORS-236、238、239 | Asset / Scene / Reflection 消费者分别依赖对应 Value、Schema、Identity 契约；真实 Gneiss 集成不作为 Caors Gate。 |
| CAORS-100～107（按实际消费） | CAORS-237 | 独立 ECS 型消费者依赖正式 Jobs 及执行契约；真实 Gneiss ECS 验收留在 Gneiss 阶段。 |
| CAORS-210～221（按实际消费） | CAORS-240 | 独立 Physics 数学消费者只验证 Caors 数学基础；Jolt 实际集成留在 Gneiss 阶段。 |
| CAORS-008、CAORS-230～240（适用的 Caors 独立消费者范围） | CAORS-241 | 汇总 Namespace、独立消费者与 ABI 证据；作为 CAORS-008 的消费者验收之一。真实三项目集成在 Gneiss 阶段引用同一 ID 完成，不阻塞 Caors 发布。 |
| CAORS-010、017、022 | CAORS-250 | CaorsBuild / SDK / Runtime 安装交付依赖公共构建与依赖机制。 |
| CAORS-250 | CAORS-251 | 安装消费者与可重定位验证依赖实际安装产物。 |
| CAORS-015、016、019 | CAORS-252 | Static/Shared 及 ABI Release 验收依赖平台、Linkage 与身份契约。 |
| CAORS-015、020、021、078～080 | CAORS-253、254 | 平台矩阵及 No-Exceptions Release 验收依赖相应探测、宿主推进与非异常路径。 |
| CAORS-019、055～060、168～170 | CAORS-255 | 跨 DLL 身份、报告、Route Lease 与回调寿命验收。 |
| CAORS-008、050、120～138、151～172、180～200、210～217（实际公开项） | CAORS-256、257 | 示例与 Migration Guide 必须反映已确认的实际公共 API；不要求所有可选 Research 先完成。 |
| CAORS-250～257、CAORS-022、所有纳入当前版本的必需领域任务 | CAORS-258 | 完整版本 Release Gate；Future/Optional/Deferred 与独立 Research 不自动纳入。发布仍须单独授权。 |

### 共享实施与共享验收（不形成额外 Hard Edge）

| 任务组 | 关系 | 说明 |
|---|---|---|
| CAORS-030/031/032/033/034/035/036/043/045 | 共享 Memory / Buffer / Budget 测试设施 | 仅按上方 Hard Edge 排序；各 ID 独立验收。 |
| CAORS-038/039/040/041/042/043/045 | 共享 Budget 状态、Permit、取消与归还测试 | 共享状态机及故障注入，不把所有任务串成单一实现任务；043 的组合验收需等待其适用预算能力，但不额外规定 041→042 的实现先后。 |
| CAORS-051/052/053/060/061 | Foundation Storage / Error 共享测试环境 | 复用测试证据，但跨 DLL、Callable、Error Category 各自关闭。 |
| CAORS-021/078～080 | No-Exceptions Async 验收 | 联合验证取消、容量失败及 timeout；不要求 078～080 先作为实现依赖关闭。 |
| CAORS-102/078～080 | Jobs Completion / No-Exceptions | 共享错误语义及验收证据；不额外规定实现先后。 |
| CAORS-040/041/042/043 | Budgeted Completion | 共享 Grant、Cancel、Close、未交付额度归还及失败注入；仅保留已明确的 Hard Edge。 |
| CAORS-074/078～088/091 | Async 综合验收 | 091 汇总适用 Native/Web、容量、Timer、取消、清理与关闭证据，不形成所有任务之间的串行边。 |
| CAORS-090/105 | Scope-owned Job | 共享实施批次；Jobs Core 不因此依赖 Async。 |
| CAORS-104/193 | Jobs Profiling | 共享 Trace / Observer 实施与 Benchmark 证据。 |
| CAORS-150～172 | Logger | CAORS-172 汇总适用结果，不重复创建逐任务报告。 |
| CAORS-180～200 | Trace / Metrics | CAORS-200 汇总适用结果，不把 Research 当成硬前置。 |
| CAORS-213/215 | Reverse-Z Projection / Frustum | 联合边界验收，仍保留两个任务；属于协同验收，不表示 215 的所有实现必须等待 213 完全关闭。 |
| CAORS-230～241 | Consumer Matrix | 各消费者只依赖实际使用能力；241 汇总，不替代真实下游阶段验收。 |
| CAORS-022/250～256 | Build / Package / Consumer | 共享同一安装及独立消费者证据，不重复实现公共构建设施。 |

### DAG 执行规则

1. **先完成 M0 只读基线与任务处置**：CAORS-000 为入口；001～005 按上方关系完成；CAORS-005 是本 DAG 的维护任务，不要求所有产品任务先完成。
2. **通过适用的全局实施准入后并行推进**：生产代码修改需有 000 基线、004 差距处置及 005 依赖顺序；Verify 任务仍须有适用的 003 基线/实际执行证据。
3. **领域之间不默认串行**：Platform、Memory、Core、Async、Data、Diagnostics、Math 可按 DAG 真实边并行；不能仅因编号或 M 阶段先后制造依赖。
4. **Research 不自动阻塞**：037、044、062、089、133、166、171、197～199、218 等仅在研究结果经确认后影响对应正式任务。
5. **综合验收不替代逐项关闭**：045、063、091、100、138、172、200、241、258 是汇总/消费者/发布 Gate；不得因 Gate 通过自动关闭其所有前置 ID。
6. **跨项目交接不循环**：230～241 在 Caors 阶段验证独立消费者；真实 Granit/Gneiss 集成在各自正式开发阶段执行。Caors 的 258 不等待尚未开始的 Granit/Gneiss。
7. **任务执行可以持续批次化**：每批只选择 Hard predecessors 已满足且范围已授权的任务；被阻塞任务保留，继续其他可执行任务。
8. **实际执行可修订 DAG**：若源码、测试或消费者核验发现遗漏/错误边，先更新本计划并说明依据；不得仅凭编号顺序推断边。公共契约变化遵守 L3 确认。

此 DAG 是依据 v0.255 现有任务范围及其明确的任务依赖/验收描述整理的计划级依赖图，不代表源码依赖、Target DAG 或已执行通过。CAORS-005 在真实 HEAD 核验后可修订具体边；当前未声称 178 项任务已经逐项源码验证。

## N9.0-B 契约覆盖检查 — B1：Platform / Memory / Core

本节是从 v0.256 权威设计反向映射到现有 CAORS/JOB 任务的覆盖索引，直接维护在本计划中，不是第二份任务清单。映射表示“有正式任务入口”，不表示任务已实现、测试已通过或所有契约已逐测试断言映射。具体实现及验收范围仍以各原任务描述和领域设计为准。

### Platform / Build / Release 契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CPB01–10 | CAORS-011–013 | Environment 读取、拥有型结果、缺失/空值/编码/名称边界；011 先调查等价能力，012 实施差距，013 验证。 |
| CPB11–13 | CAORS-011（调查入口） | 写入/Set/Unset 仍按 CPB-E 明确暂缓研究；不因覆盖检查新增写入实现或 Release Gate。 |
| CPB14–18 | CAORS-014、017、258 | Web 宿主环境来源、Build Key 有效依赖及配置策略；014 为 Research，按设计边界处理，不默认读取 URL/Local Storage。 |
| CPB19–26 | CAORS-010、015、022 | CMake/C++ 探测一致性、Host/Target、Capability、未知平台及 Platform Core 边界。 |
| CPB27–30 | CAORS-016、019、022、252、255 | Linkage 解析、跨模块身份域、Static/Shared 及 Native Runtime 交接验收。 |
| CPB31–38 | CAORS-017–019、022、250–255、258 | 依赖复用、ABI/Build Info、GLM 配置、代码寿命及最终消费者/发布闭包。 |
| CPB39–45 | CAORS-020、021、078–080、091、253、254 | Web 宿主推进、单线程基线、无异常路径、Native/Web 生命周期及 Static/Shared 验收。 |
| CPB46–50 | CAORS-010、015–019、022、250–258 | 安装 Include/生成头/Export/Usage Requirements、跨项目消费者、AUTO 默认及发布平台矩阵。 |
| CMB01–18 | CAORS-010、015–017、022、250–252 | 公共纯 CMake 模块、探测、Warning、Sanitizer、Linkage、Dependency、Testing 与 Package 消费。 |
| DPM01–12 | CAORS-017、022、250、251、258 | Catalog、显式 PACKAGE/SOURCE、Parent Target、Cache、Bootstrap、Host/Target、升级及许可证/发布核验。 |
| TGT01–12 | CAORS-010、015–019、022、250–256、255 | 逻辑 Target/物理库/Runtime、传递依赖、Static 最终链接、Export、组件闭包、跨 DLL 与独立消费者。 |
| TST01–12 | CAORS-010、022、各领域原任务、250–258 | 纯 CMake Testing 模块由010/022覆盖；具体测试类别、故障注入、Sanitizer、证据和 Benchmark 由领域任务及发布门禁落实。 |
| CI01–12 | CAORS-003、022、各领域原任务、250–258 | 基线、代表性矩阵、No Exceptions、安装消费者、实际平台执行及发布必需门禁；未运行不算通过。 |
| PKG01–12 | CAORS-017、022、250–258 | CaorsBuild/SDK/Runtime、Development/Runtime 分离、离线包、许可证、Manifest、SHA256 与可重建验收。 |

### Memory / Byte Storage / Budget 契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CBS01–05 | CAORS-030、031 | Memory Block、Byte Buffer、Shared Buffer、Freeze、Writable Alias；复用已有实现，补缺失边界。 |
| CBS06–14 | CAORS-035、036（及031） | 受控独占 Writer、初始化范围、完成长度、Backend terminal、等待取消及 Backing 转移。 |
| CBS15–28 | CAORS-032–034、038、039、043、045 | Reservation/Backing、Slice 计费、容量、扩容峰值、Freeze Copy、失败保留及动态 Budget。 |
| CBS29–30 | CAORS-035、036、040–043、078–088、091 | Writer 共享所有权准备、IO 失败不发布未初始化数据、异步取消及真实 Backend 终态；按实际消费者联合验收。 |
| CBS31–34 | CAORS-231、235 | Granit Transfer 与 Gneiss IO 的拥有型/借用型输入、Source Consumed、GPU Mapping Lease；真实领域集成分别留在下游阶段。 |
| CBS35 | CAORS-044 | Budgeted Memory Resource 独立 Research；不自动成为当前版本硬门禁，研究确认需要实施后再按授权更新原任务分类。 |
| CBS36 / CAI01–02 | CAORS-031、032–036、043–045、231、235 | Freeze/Writer/Backing/异步取消及 IO/Transfer 消费者验收；零拷贝性能不是正确性 Gate。 |
| CBE01–09 | CAORS-038、039、043、045 | 同步 Reservation、动态 Limit、Overcommitted、线性化、快照及额度语义。 |
| CBE10–27 | CAORS-040–043、078–088、090、091；相关 JOB | 异步等待、FIFO、Grant/Cancel/Close、唯一交付、队列容量、非阻塞与进展策略；CAI06/CAI23 协同，不建立重复框架。 |
| CBE28–30 | CAORS-043、045 | Composition Root 配置边界、多预算 Try-all/Rollback；不建立复杂预算树，不承诺全局原子可见。 |
| CBE31–42 / CAI06–07/13 | CAORS-040–043、078–091；JOB-020/021 | Executor Permit、Continuation、等待队列、清理保底容量、关闭竞争及 JOB 第三方 Permit 复用；具体 Hard Edge 仍只按 DAG 表执行。 |

### Core / Error / Lifetime 契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CCE01–08、CCE11–16 | CAORS-051–054 | Erased Storage、SBO、不可移动对象、候选替换、Owned Object、Callable、Graph Plan/Execution 分离。 |
| CCE09–10 | CAORS-230、237（条件消费者） | Granit Render Feature 与 Gneiss Builder/Adapter 复用 Caors 擦除设施；Caors 阶段只做独立消费者验证。 |
| CCE17–27、CCE45–49 | CAORS-050、055–060、063；相关 Logging 任务 | Error/Result API 迁移、有界拥有型 Report、Cause Chain、Warning/Partial Success 语义、Category 及独立消费者。 |
| CCE28–32、CCE35–44 | CAORS-019、051–053、055–061、063、255 | Identity/Access/Lifetime 分离、Shared Library Owner、宿主代码寿命、卸载前排空/销毁及跨 DLL 报告/回调。 |
| CCE33 | CAORS-062 | Lifetime Attachment 保持 Research；不强制所有擦除对象携带 Code Token。 |
| CCE34 | CAORS-063（基础消费边界）；Gneiss 原子任务待N9.2 | Gneiss Module Generation 属 Gneiss 领域所有权；Caors 提供底层代码寿命设施，不把 Generation Manager 实施到 Caors。 |
| CCE43 | CAORS-160–170 | 异步日志记录的文本、Category 与回调代码寿命。 |
| CAI03–05 | CAORS-051–063、230、237、255（按实际消费） | Storage/Callable、Error/Result/Report、DLL/Code Lifetime 的测试与消费者边界；真实 Granit/Gneiss 集成不作为 Caors 发布前置。 |

### B1 覆盖结论与显式保留项

- 本批所有必需的 Platform/Build、Memory/Byte Storage/Budget、Core/Error/Lifetime 契约均已找到现有 CAORS/JOB 任务入口；本结论仅表示文档级任务映射，不表示测试断言已逐条完成或实现已验证。
- 明确暂缓/研究项保持原状态：CPB11–13 的环境写入（CPB-E）；CPB14 的 Web 宿主环境来源调查；CBS35 / CAORS-044 的 Budgeted Memory Resource 研究；CBE14 与 CAI06/CAI23 的联合研究；CCE14 按需评估 Const Callable；CCE33 / CAORS-062 的 Lifetime Attachment 研究。它们不自动成为 Release Gate。
- 条件消费者能力（CCE09/10、CBS31–34、部分 CCE34）只在对应下游项目按正式开发顺序实施时进行真实集成验收；Caors 阶段通过独立消费者验证基础契约，不提前实现 Granit/Gneiss 领域系统。
- 本批未发现需要新增 CAORS/JOB Task ID 的必需契约缺口；如后续 CAORS-005 的实际源码、测试或消费者核验发现缺口，优先扩展原任务，确无既有任务可承载时再经授权新增。
- 本批不改动 Hard Dependency DAG。契约覆盖关系不是额外 Hard Edge；任务顺序仍以本计划上方 DAG 为唯一依据。

## N9.0-B 契约覆盖检查 — B2：Execution / Async / Jobs

本节从 Caors Async Coordination、Budget / Execution、Jobs Design 及 Jobs Implementation Plan 反向映射到现有 CAORS/JOB 任务。映射表示存在正式实施或验收入口，不表示源码已满足、测试已运行或任务已关闭。JOB-010–054 保留各自原编号及 Verify 范围；CAORS-100 负责 JOB 历史归档/证据映射，CAORS-101–105 负责当前 Jobs 扩展，不能互相替代。

### Async 契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CAE45–49：惰性 Task、Operation 分离、受控 Symmetric Transfer、Awaiter | CAORS-071–073 | Task 与外部 Operation 分离；分段转移不是 Yield；Awaiter 接入受 Permit / Executor 规则约束。 |
| CAE50–53：执行存储、清理、历史结果及分配策略 | CAORS-075–077 | Operation State / Frame 分离、终态后尽早清理、历史观察不保活 Frame；不强制双重分配。 |
| CAE54–57：Ready、所有权、Scope、Allocator | CAORS-074–077、091 | Ready、Producer Terminal、Cleanup Complete、Scope Drained 分别判断；历史 Operation 不访问已销毁 Scope；验证结果 Allocator 寿命。 |
| CAE58–64：正常取消、错误分类、Outcome、无异常路径 | CAORS-078–080、083、091 | 正常取消不默认 Fatal；Admission / Outcome / Business Result 分离；非抛出观察及 No-Exceptions 正常路径需要实际运行。 |
| CAE65–72：动态组合、When All / Any、Group Cancel | CAORS-081–083、089 | 同类型 Shared 优先；异构观察保持 Research；When Any 不取消其他生产者；Group Cancel 仅撤回等待；就绪选择遵守既定规则。 |
| CAE73–79：外部 Completion、Shared / Unique 交付、放弃 | CAORS-084–086 | 单消费者状态机、Move-only Unique、最多交付一次、未交付结果安全释放；放弃观察不默认取消生产者。 |
| CAE80–84：终态、领域销毁、Budget Wait、Executor 恢复及 Permit | CAORS-073、076–078、087–090、091；相关 JOB | 实际生产者终态与等待者取消分离；领域资源在合法执行域销毁；Budget Wait 与唯一交付联合验收；不绕过 Permit / Scope。 |
| CAI20-A/B/C | CAORS-075–077 | 状态审计、执行成员提前清理、历史 Handle / Scope / Allocator 测试；优先单 State 清理，不强制两次分配。 |
| CAI21-A/B/C | CAORS-078、079、083、091 | 正常取消非 Fatal、非抛出观察、Native/Web 无异常路径；外层 `as_result` 不替代底层正常失败实现。 |
| CAI22-A/B/C | CAORS-081、082、089 | 动态同类型 Shared 组合、取消及并发；异构观察继续 Research；候选选择规则不冻结为实现 API。 |
| CAI23-A/B/C/D/E | CAORS-035/036、040–043、084–090、231/235（按实际消费） | 外部单消费者状态机、移动交付、取消/完成/放弃竞争、Reservation / Writer / GPU Owner 生命周期；真实 IO / Transfer 领域消费仍分别留在 Gneiss / Granit 阶段；签名仍按授权及实现核验细化。 |

### Budget Wait 与 Executor Permit 协调覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CAI06-A～E：Budget Wait 状态机、取消关闭竞争、FIFO/容量、唯一交付、IO/Chunk | CAORS-040–043、078–088、090；JOB-020/021 | 固定额度等待可独立实施；Grant / Cancel 唯一仲裁、先预留再交付、未交付 Reservation 归还、锁外投递；IO/Chunk 真实领域消费者留在 Gneiss 阶段。 |
| CAI07-A～C：动态 Limit、快照/超额、并发 | CAORS-038–043 | 动态降额不撤销已有凭证；超额期间拒绝新增正额度；快照及线性化由原 Budget 任务覆盖。 |
| CAI13：第三方 Permit 复用 | JOB-020/021、CAORS-073、087、103 | 复用 Continuation Permit / 外部 Executor Adapter；不为 Budget Wait 再造 Permit 框架。 |
| CBE10–27、CBE31–42 | CAORS-040–043、078–091、090；JOB-020/021 | 等待队列、Executor Permit、Continuation、关闭竞争及清理保底容量共享设施；CAI06/07/13 的联合关系不自动形成所有任务的串行边。 |

### Jobs 当前扩展契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CJI26–29：Failure Policy / Cancel Remaining | CAORS-101 | 保留 Continue Independent；验证现有传播并按确认契约补充可选 Cancel Remaining；已开始节点必须退出，取消竞争不能伪造终态。 |
| `await_job` 观察及 Completion 接纳失败 | CAORS-102；CAORS-078–080（协调） | 观察实际 Job 终态；撤回等待不取消 Graph；Completion 接纳失败遵守非异常路径。协调关系不是默认 Hard Edge。 |
| Run / Graph / Scratch Budget 与接纳失败 | CAORS-103；JOB-015、030、033、051（适用部分） | 逐点分配失败、Busy / Permit 回收、Joined OOM、预算及接纳契约；历史异常关闭退出码不证明 No-Exceptions 恢复。 |
| CJI45–48：Jobs Profiling | CAORS-104、193 | 区分依赖等待与执行时间、可选粒度、禁用开销；与 Trace 共享设施及证据，不重复建框架。 |
| Scope-owned Job | CAORS-090、105；JOB-031/032/042/053/054（适用部分） | 090/105 共享实施批次；先预留 Scope Activity / 观察交付，再接纳 Run；取消传播及实际清理后释放；Jobs Core 不因此依赖 Async Runtime。 |
| ECS / Recording 独立消费者 | CAORS-106、107 | Caors 阶段验证正式 Jobs API、Run Binding、分片、Domain、Callable、失败及完成；真实 Gneiss ECS 和 Granit Recording 集成分别留在对应正式开发阶段。 |

### JOB-010–054 专项 Verify 映射

JOB-010–054 的25项任务均保留原 Verify 身份及各自验收范围。下表说明它们与当前 CAORS 扩展任务的协调入口；这不是将 JOB 任务合并进 CAORS，也不表示存在未列出的 Hard Dependency。

| JOB 任务 | 专项范围 | 当前 CAORS 协调入口 | 关系说明 |
|---|---|---|---|
| JOB-010 | Typed Builder / Graph / Run Binding | CAORS-101、106、107 | 图构建及独立消费者使用正式类型约束。 |
| JOB-011 | `submit_bound` 接纳、Binding 寿命 | CAORS-101、103 | 统一 Run 接纳、失败保留及终态释放。 |
| JOB-012 | Partition / Parallel Blocks | CAORS-101 | 分片、尾块、取消及 Scratch 语义。 |
| JOB-013 | Fragment Builder / Append | CAORS-101、103 | 构建失败不发布半拓扑，并覆盖分配失败。 |
| JOB-014 | Transform / Reduce / Scan | CAORS-101 | 算法语义、固定块序、重叠及取消。 |
| JOB-015 | 算法分配失败 / No-Exceptions | CAORS-103、091 | 复用分配故障及无异常实际运行验收。 |
| JOB-020 | Continuation Permit | CAORS-073、087、103、105 | Permit 单次消费、释放及资源寿命。 |
| JOB-021 | 外部 Executor Adapter | CAORS-073、087、103、105 | 投递失败保留 Work Item、关闭兑现及排空。 |
| JOB-022 | Driver Slot / Action | CAORS-072、087 | Driver 状态、合并唤醒、无 lost wakeup。 |
| JOB-023 | Driver Executor Ref / Reserve | CAORS-072、087 | Idle Drain、停止与业务取消分离。 |
| JOB-024 | `with_drivers` / 全局席位 | CAORS-072、087、104 | 全局与每 Run 限额、关闭竞争及性能。 |
| JOB-030 | Joined Subgraph Budget | CAORS-101、103 | 动态节点预算、深度及失败原子性。 |
| JOB-031 | Joined Subgraph Completion | CAORS-101、105 | 父回调、Scratch 清理、子图终态及父后继可见性。 |
| JOB-032 | Subgraph Cancel / Close | CAORS-101、105、087 | 接纳线性化、Close、取消与失败传播。 |
| JOB-033 | `parallel_for_joined` | CAORS-101、103 | 复用 Joined Subgraph，覆盖驱动、递归、分配失败及性能。 |
| JOB-040 | Lane 身份 / 接纳 / 容量 | CAORS-101、103 | 稳定地址、独立容量及创建失败。 |
| JOB-041 | Lane 权重 / Pool 并发 | CAORS-101、104 | 加权机会不是 CPU 时间保证；覆盖混合负载与观测。 |
| JOB-042 | Lane Close / Drain | CAORS-073、087、103 | Permit 归属、Driver 重排队及 Idle Drain。 |
| JOB-043 | Manual Lane / Web 推进 | CAORS-072、073、091 | 有限推进、单线程 Web 与非阻塞语义。 |
| JOB-044 | Lane Benchmark | CAORS-104 | P95/P99、吞吐、利用率及外部 Pump 口径。 |
| JOB-050 | Executor Domain Binding | CAORS-101 | Required / Preferred、默认域及非法绑定拒绝。 |
| JOB-051 | Multi-domain Admission | CAORS-101、103 | 全部必要资源预留后发布、失败归还及跨域可见性。 |
| JOB-052 | Required / Preferred 执行限制 | CAORS-101 | 不绕过 Required，不允许非法 Inline / wait / help。 |
| JOB-053 | Subgraph Domain Inheritance | CAORS-101、105 | 默认继承父域，显式映射不创建新 Executor 或降级 Affinity。 |
| JOB-054 | Multi-domain Cancel / Close | CAORS-087、091、101、105 | 跨域取消、关闭、回调、排空及驱动一致性。 |

### B2 覆盖结论与显式保留项

- CAE45–84、CAI20–23、Budget Wait 相关 CAI/CBE、CJI26–29/45–48 及 JOB-010–054 均已找到现有 CAORS/JOB 任务入口；这是文档级映射，不表示测试断言已逐条运行或实现已通过。
- JOB-010–054 共25项仍是独立 Verify 任务；CAORS-100 只负责历史 JOB-000–009 归档及 B–F 证据映射，不替代25项专项验收，也不重新实施 JOB 历史已完成内容。
- CAORS-101–105 承载当前 Jobs 扩展；CAORS-090/105 共享 Scope-owned Job 实施，CAORS-104/193 共享 Profiling 设施。共享实施或证据不自动产生双向 Hard Dependency。
- 保留 CAORS-089 异构观察 Research；CAI22 的异构观察部分不自动成为版本 Gate。CBE14/CAI06/CAI23 联合研究继续按原状态处理。
- CAORS-106/107 是 Caors 阶段的独立 ECS / Recording Consumer；真实 Gneiss / Granit 集成不作为 Caors Release 的循环前置。
- 本批未发现必须新增 CAORS/JOB Task ID 的文档级缺口。CAORS-005 仍须在固定源码 HEAD、完整实现、测试和 CI 上核验；若发现实际缺口，优先扩展原任务。
- 本批不新增 Hard Dependency。契约映射及 JOB 协调入口不是额外 DAG 边；实施顺序仍以本计划 Hard Dependency 表为唯一依据。

## v0.118 补充
CAORS-050 扩展范围：CCE45–48 Error API 修改及回归；核验 Caors/Granit/Gneiss 调用点，CAORS-063 消费者验收。沿用现有任务编号，不新增重复任务。

## v0.119 — Result API（已确认）
CCE49：result<T,E> 提供成员 ok()/failed()，保留 has_value() 和显式 bool（真为成功），移除 succeeded()；保留 caors::ok()/fail() 自由函数。Error 继续遵守 CCE45–48，无 bool。CAORS-050 实施，CAORS-063 消费者验收；当前固定基线 99db6521cfff3004f43a301811e7e816f4dafc9e 的 error.h/result.h 已确认查询 API 差距；不代表其他契约未实现。

## v0.122 Namespace 协调
CNP01–36 已确认，Data 默认扁平（CNP20 修订）；目标命名以 [命名空间策略](../../design/namespace-policy.md) 为准，历史 API 示例不代表最终命名。Data 具体命名及 CAORS-008 已确认。

## v0.123 确认记录
CNP01–36（CNP20 Data 扁平）及 value_patch、value_builder、value_path_error、value_patch_error 目标命名确认；CAORS-008 Public Namespace Consolidation 确认。CAORS-000 先做符号清单与冲突审计，008 分批迁移声明、ADL、traits、ABI 与消费者；063/138/241 验收。旧 API 示例仅作历史证据。

## v0.124 Meta API correction
Canonical target: caors::meta::any_ref / const_any_ref replace retired Caors instance. Owning any is move-only; value_ref::read returns owning any, try_borrow/try_borrow_const return borrowed references. Host and registry generation must outlive borrows. Historical instance examples are not target API. See migration design for GCM79–100.

## v0.129 文档治理
DAP01–24 已确认，见[执行与授权规则](../../plans/caors/governance.md)。AGENTS 仅稳定入口，不重复实施契约。Caors 原地演进，Granit/Gneiss 隔离重建。

GC-A02 上游新增需求（Planned）：CAORS-000 核验现有类型 GUID API；暂挂现有 CAORS-120/134/138 审计、GUID codec 与消费者验收协调，独立实施任务及依赖在 N9/上游任务细化时确认，不冻结新编号。权威见 [caors-data-meta-serialization-design](../../design/data-meta-serialization.md)。

## GC-A08 上游协调（Planned）
CAORS-000 核验 Schema/Fingerprint 及迁移现状；CAORS-128–131、136–138 为候选关联任务，核对后细化范围与依赖，不提前新增或冻结重复任务。验收逻辑 Schema Fingerprint、显式版本、相邻升级链、缺步失败、未知字段保留及候选失败不改变输入。

## CA-A01–15 差距计划执行规则（Accepted）
按当前固定源码逐能力审计；Retain/Verify 优先，Extend/Refactor/Replace/Implement/Retire 须有实际差距。完成且验证充分移出待办，保留原编号及证据；未知先写 Verification Specification（源码、契约、证据、未知项、测试、关闭条件），确认缺口写 Implementation Specification（现状、目标、范围、非目标、API 影响、依赖、验收）。不强制每项独立文件。JOB 独立收敛，合并重复任务保留映射；上游及下游按实际能力 DAG 更新。

早期源码线索及共享验收规格见[历史审计证据](../../records/history/caors-design-audit.md)。

## F01.1 依赖归属与构建边界
DEP01–12 已确认，权威契约见 [Caors Platform & Build](../../design/platform-build.md)。F01.7 CMB01–18 已确认；具体 API 与目录细化仍为候选；各项目保留领域配置及直接依赖目录。

## F01.7 已确认构建入口
采用 [Caors Platform & Build](../../design/platform-build.md) CMB01–18 及详细结构；Caors 增量实现，Granit/Gneiss 消费同一公共模块。CAORS-010/015–019/022 原编号不变；DPM01–12 已确认；F01.3 TGT01–12 已确认，不新增任务。

F01.4 API01–12 已确认见 [Platform & Build](../../design/platform-build.md)；不新增任务，不改变已确认领域契约。

F01.5 PLT01–12 已确认见 [Platform & Build](../../design/platform-build.md)，不新增任务；平台实际验收待实施。

F01.6 PKG01–12 已确认见 [Platform & Build](../../design/platform-build.md)，复用原发布任务，不新增编号。

## F02.1 测试基础设施已确认
见 [Platform & Build](../../design/platform-build.md) TST01–12；复用既有任务及测试，不新增编号，不关闭任务。

F02.2 CI01–12 已确认见 [Platform & Build](../../design/platform-build.md)；按适用能力及实际影响闭包验收，不新增任务。

F02.3 BM01–12 已确认；F02.4 EVD01–12 已确认见 [Platform & Build](../../design/platform-build.md)；复用原 Benchmark/领域验收任务，未冻结阈值，不新增任务。

## 当前版本实施顺序（F03）
正式开发顺序：Caors → Granit → Gneiss。每个项目完成当前已确认版本范围的全部必需契约与验收、固定可消费版本后，进入下一项目正式实施；不新增虚假技术依赖。项目内部按实际 DAG 推进；上游缺陷按原契约修复并重新验收、更新 Pin。明确 Future/Optional/Deferred 不自动纳入版本；不得以检查点缩减版本。 权威：[AFR / SLC](../../plans/caors/delivery.md)。

## N9.0-B 契约覆盖检查 — B4：Diagnostics（Logging / Trace / Metrics）

本节从 Caors Diagnostics / Logging（CDL01–80）及 Trace / Metrics（CTM01–44）权威设计反向映射到既有 CAORS 任务。映射表示存在正式实施、研究或验收入口，不表示实现已满足、测试已运行或任务已关闭。普通任务沿用轻量化证据策略；CAORS-172/200 汇总适用证据，不生成逐任务独立报告。

### Logging 契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CDL01–08：共享设施、静态 Logger、初始化及静态文本寿命 | CAORS-150–152、160、172 | 150 核验现有设施；152 扩展静态轻量 Emitter；151/160 补齐拥有型记录及字段寿命；不让静态 Logger 拥有 Service。 |
| CDL09–14：动态名称、Bound Logger、默认/显式 Route | CAORS-152–155、168 | 静态与绑定具体类型分离；默认 Route 不拥有 Service；显式 Route 与 Route Lease 保活；不建立通用 Service Locator。 |
| CDL15–20：Channel、过滤、Correlation Context | CAORS-151、156、159；CTM 对应 184/185 | Channel 与 Category/Source 分离；分段最长前缀匹配；Correlation 不替代领域身份；跨异步传播优先显式 Context。 |
| CDL21–28：Error、结构化/格式化 API、Lazy、Best-effort 与递归 | CAORS-151、158、160、163、169、172 | Caors Error Code 与拥有型记录；禁用时不格式化、不求值 Lazy 实参；Sink/Formatter 故障隔离；错误传播不逐层重复记录，独立系统事件仍可记录（B05-D08）。 |
| CDL29–31：数量/字节预算、丢弃可观察、复用 Log Buffer | CAORS-160–163 | 固定槽、预分配、Drop/Truncate 策略、合法 UTF-8 截断及原因计数；不默认引入第二套日志队列。 |
| CDL32–37：同步分发、宿主 Pump、可选后台、Web 与关闭 | CAORS-164–168、172 | 同步 Sink 与宿主 Drain 为基础；后台分发 CAORS-166 保持 Research/Optional；Web 不强制线程，Flush/Close 非阻塞；Logger 不强制依赖 Async/Jobs。 |
| CDL38–40：Logger/Trace/GPU Metrics 分离及旧设施退役 | CAORS-150、172、233；Granit GDT | Logger、Trace、Metrics、可靠 Report 独立；GPU Metrics 属 Granit GPU 观测，不混入普通日志；Gneiss 不重复实现 Caors 通用日志设施，实际旧设施退役在 Gneiss 阶段验收。 |
| CDL41–50：具体类型、Route Lease 与优化原则 | CAORS-152–155、168、171、172 | Static Logger 不含 Service weak_ptr；Bound Logger 显式绑定；单次发射解析 Route 一次；Lease 保活；首版正确性优先，lock-free/路由优化由 Benchmark 决定。 |
| CDL51–56：Severity Gate、Lazy Formatter、Channel 匹配及 Sink 过滤 | CAORS-156–158、172 | 保守快速过滤；禁用日志不读钟/不格式化/不求值 Lazy 参数；不强制全局 Channel Registry。 |
| CDL57–66：固定槽、分配、Drop/Truncate、UTF-8、丢弃原因及 Fatal | CAORS-160–163、172 | 接纳后默认无动态文本分配；超预算按明确策略 Drop/Truncate；截断合法且可观察；Fatal 不替代业务故障状态。 |
| CDL67–72：Drain、Flush Watermark、Close 与 Web | CAORS-164–168、172 | 有界批次、队首槽保留至 Sink 返回、Flush 覆盖已接纳记录的连续终态但不等于持久化；Close 停止接纳并处理在途 Lease；Web 宿主推进。 |
| CDL73–80：默认 Route 更新、Bound Route 固定、DLL、代码寿命及性能 | CAORS-153–155、168–172、255 | 静态 Logger 跟随新默认 Route，Bound Logger 不自动切换；跨 DLL 默认 Route 唯一性由宿主/导出边界保证；插件回调遵守代码寿命；热路径性能以实测为准。 |

### Trace / Metrics 契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CTM01–04：Logger/Trace/Metrics/Report 分离及同步 Zone | CAORS-150、180、181、200 | 复用现有 trace_sink/scoped_zone；Zone 表示同线程执行区间；禁用时不进行不必要时钟读取。 |
| CTM05–09：Async Span、跨线程、Instant、Latency/CPU、Coroutine | CAORS-182、183、192、200 | Span 表示逻辑寿命，Zone 表示执行区间；挂起时间不计入 CPU 执行；Instant 不伪装持续区间。 |
| CTM10–17：Trace/Span Identity、Context 与异步传播 | CAORS-184、185、192 | 显式 Trace/Span 身份及 Context 优先；TLS 仅作局部投影，不作异步权威；Symmetric Transfer 按实际恢复帧传播语义验收。 |
| CTM18–19：轻量静态 Tracer 研究与显式 Trace Sink | CAORS-180、181、197（研究入口） | 保留显式 Sink；CAORS-197 同时评估轻量静态 Tracer 入口是否必要，先确认现有入口等价性，不冻结公共 API，不自动成为 Release Gate。 |
| CTM20–28：Session、Generation、捕获边界、有界 Buffer 与丢弃 | CAORS-186–188、200 | 独立 Capture Session/Generation；迟到记录不得污染新 Session；不完整区间明确标记或按已声明策略忽略；首版预分配、有界、非无限阻塞；Per-thread Buffer 由测量决定。 |
| CTM29–34：Counter、Gauge、Peak、Histogram 与 Snapshot | CAORS-189、190、194、200 | Counter 单调累计；Gauge/Peak 分离；领域定义 Metrics Snapshot；多指标一致性范围明确；Histogram 仅按实际需求决定，不作为默认 Release Gate。 |
| CTM35–36：Executor Work 与 Job Node 计时 | CAORS-104、191、193、200 | Work Observer 不等于 Node 计时；Jobs Profiling 继承 CJI，CAORS-104/193 共享观测设施及证据，不重复建设。 |
| CTM37–40：Memory Metrics、Allocation Trace、递归与 Leak Report | CAORS-194–196、200 | 当前/峰值统计与逐分配 Trace 分离；逐分配日志非默认；诊断递归不破坏业务分配；Leak Report 拥有型、有界且不依赖普通日志可靠交付。 |
| CTM41：异步 Trace 的文本及代码寿命 | CAORS-182、184、186–188、200 | 跨线程/异步记录使用拥有型字段或受控 Lease；卸载后不调用插件代码；捕获代与迟到事件策略共同验收。 |
| CTM42：外部 Profiler | CAORS-198 | 可选 Integration Research；不冻结第三方依赖，不阻塞基础 Trace/Metrics。 |
| CTM43：CPU/GPU Clock Domain | CAORS-200；Granit GDT | Caors 只定义 CPU 侧观测边界；GPU 时间戳、跨时钟域校准及 Backend 语义由 Granit GDT 负责，不在 Caors 重复实现 GPU Metrics。 |
| CTM44：诊断性能 | CAORS-199、200 | Benchmark 先研究/测量，优化以实际数据为依据；不得为了计时默认改变正常 GPU 同步行为。 |

### B4 共享实施、依赖及明确保留项

| 任务关系 | 关系类型 | 说明 |
|---|---|---|
| CAORS-056、151 → CAORS-160 | Hard Dependency（已有） | 拥有型结构化 Log Record 依赖分类快照及基础记录字段。 |
| CAORS-152 → CAORS-153、154 | Hard Dependency（已有） | Bound Logger 与默认 Route 依赖静态 Emitter / Logger 入口。 |
| CAORS-153、155、165、170（适用部分）→ CAORS-168 | Hard Dependency（已有） | Route Replace / Close 覆盖在途 Lease、交付及跨模块回调寿命。 |
| CAORS-161 → CAORS-167 | Hard Dependency（已有） | Flush Watermark 建立在有界记录接纳及批次边界上。 |
| CAORS-184、186 → CAORS-187；CAORS-186、187 → CAORS-188 | Hard Dependency（已有） | Capture Identity 依赖显式上下文和有界 Buffer；迟到事件依赖 Generation 与 Buffer 边界。 |
| CAORS-150–170（必需能力）→ CAORS-172 | Release/Acceptance Gate（已有） | Logger 综合验收汇总适用结果；CAORS-166/171 Research 不自动阻塞。 |
| CAORS-180–196（必需能力）→ CAORS-200 | Release/Acceptance Gate（已有） | Trace/Metrics 综合验收汇总适用结果；CAORS-197–199 Research 不自动阻塞。 |
| CAORS-104、CAORS-180–192（适用能力）→ CAORS-193 | Coordination / Shared Implementation（已有） | Jobs Profiling 复用 Trace/Observer；共享设施与证据，不重复实现。 |

明确保留：CAORS-166 后台分发、CAORS-171/199 Benchmark、CAORS-197 Export/静态 Tracer 入口研究、CAORS-198 外部 Profiler、CTM31 Histogram 需求评估，均不自动成为基础版本 Release Gate。CTM43 的 GPU Clock Domain 实际验收归 Granit GDT。CDL40 的 Gneiss 旧设施退役在 Gneiss 阶段验收，不要求 Caors 反向依赖 Gneiss。

### B4 覆盖结论

- CDL01–80 与 CTM01–44 均已找到既有 CAORS 任务、综合验收或明确的可选/研究归属；本结论是文档级映射，不代表逐测试断言已完成。
- 本批未新增 CAORS/JOB Task ID，未关闭任何任务，未改变既有任务分类。
- 本批不增加 Hard Dependency；现有 DAG 中 Logger、Trace、Flush、Capture、Jobs Profiling 的关系保持不变。覆盖关系不自动形成新的串行边。
- CAORS-172/200 汇总适用验收证据；普通任务不创建逐任务验收文档。研究项只有在研究结果经授权确认后，才沿原任务更新范围/分类。
- 实际实现、测试运行、跨 DLL、Native/Web 与当前 HEAD 的证据仍由 CAORS-005 及各原任务按授权核验；设计映射不等于验收通过。

## N9.0-B 契约覆盖检查 — B5：Math / Consumer / Release

本节从 Caors Math Architecture（CMA01–48）、Consumer Matrix（CAORS-230–241）及 Release / Package 契约反向映射到既有 CAORS 任务。映射表示已有正式任务入口及范围，不表示实现、测试、跨 DLL 或平台验收已通过。真实 Granit / Gneiss 集成仍在各自正式开发阶段执行，不形成 Caors Release 的循环前置。

### Math 契约覆盖

| 权威契约范围 | 原任务入口 | 覆盖性质与边界 |
|---|---|---|
| CMA01–05：GLM 基础、Packed Value、配置及 ABI | CAORS-018、019、210、219、252、255 | 018 核验 GLM Usage Requirements/配置传播；210 核验公开数学语义；219/255 核验独立消费者、跨模块 ABI 与 Build Info。sizeof 不等于完整 ABI 保证。 |
| CMA06–12：坐标、单位、向量与矩阵约定 | CAORS-210、211 | 右手、Y-Up、−Z Forward、弧度、米、Column Vector、Parent × Local；公共约定由 Caors 定义，领域转换由消费者明确执行。 |
| CMA13–18、20–23：TRS、Affine、受检分解及 Keep World 数学基础 | CAORS-211、220 | Caors 提供 TRS Value、完整 Affine 运算及受检分解；剪切不可静默丢弃。Keep World 的层级事务与失败恢复由 Gneiss 验收。 |
| CMA19：Compact Affine | CAORS-218（按需 Research） | 按实际需求和测量研究；不是当前必需 API，也不自动成为 Release Gate。 |
| CMA24–26：Quaternion 旋转等价、Euler 顺序及 Display State | CAORS-212、220 | 分量相等与旋转等价分离；Euler 顺序明确；显示状态不进入基础 Transform。Gneiss 的编辑器显示与领域状态由 Gneiss 验收。 |
| CMA27–31：Clip Depth、Reverse-Z、投影及深度映射 | CAORS-213、215；Granit GDT | Caors 验收数学投影、有限/无限远及 Frustum 数学；Reverse-Z 非唯一默认。Granit 验收 Backend Depth Clear/Compare、Viewport 与 Depth Reconstruction。 |
| CMA32–34：Bounds、Frustum 与 Culling 归属 | CAORS-214、215；Granit Render/Culling | Caors 提供 AABB/Frustum 数学及保守分类；Visibility、Spatial Index 与实际渲染 Culling 归 Granit。 |
| CMA35–37：CPU / GPU 布局边界 | CAORS-219；Granit Binding / Shader | Caors 验证 CPU Packed Value 与 ABI；GPU Packing、Shader Layout、直接 Copy 的布局验证归 Granit，不从 CPU sizeof 推断 GPU ABI。 |
| CMA38–41：Jolt 转换及刚体姿态约束 | CAORS-221；Gneiss Physics | Caors 提供 Rigid Pose/Affine 分离所需数学基础；JPH 转换、Shape Scale、Body Pose 及不可表达 Transform 的领域处理归 Gneiss。Caors 不依赖 Jolt。 |
| CMA42–44：持久逻辑分量及 Math Integration | CAORS-216、217 | Meta Registration 与版本化 Record Codec 使用逻辑字段；持久化不依赖 GLM 原生内存布局。 |
| CMA45–47：Double Precision、SIMD 与批量优化 | CAORS-218（Research）及 210/219 的布局约束 | 不强制 Double Precision World；SIMD 不默认改变公开布局；批量优化由 Benchmark 证明，不自动形成基础 Release Gate。 |
| CMA48：依赖方向 | CAORS-010、017、210–221、258 | Caors Math 不依赖 Granit、Gneiss 或 Jolt；消费者按实际 Usage Requirements 依赖 Caors。 |

### Math 原任务范围与依赖

| 任务 | 任务完成条件摘要 | 领域边界 |
|---|---|---|
| CAORS-210 | GLM 配置、公开别名、坐标/单位/矩阵约定及现有测试实际运行；ABI 由 219/255 验收。 | 不用 sizeof 代替 ABI。 |
| CAORS-211 | TRS/Affine、仿射逆、法线逆转置、剪切、负号规范化、受检分解及重组容差。 | 不包含 Gneiss Hierarchy Transaction。 |
| CAORS-212 | 独立旋转等价判断及受检边界；保留分量比较语义。 | 不改变 nearly_equal。 |
| CAORS-213 | Reverse-Z 透视、有限/无限远、Zero-to-one 映射及非法输入边界。 | 不定义 Granit GPU Depth State。 |
| CAORS-214 | AABB 空/零体积、仿射八角点、非有限及溢出策略。 | 复用现有测试并补实际运行证据。 |
| CAORS-215 | 六平面保守 Frustum Classification、有限/无限远、Reverse-Z 与退化边界。 | Hard 依赖 213；Granit 实际 Culling 单独验收。 |
| CAORS-216 | Math Meta 注册的 Stable Type ID、属性、Generation、冲突及安装消费者。 | Native type_id 与持久身份分离。 |
| CAORS-217 | 版本 1 Math Record Codec、逻辑字段、往返及兼容向量。 | 不序列化 GLM 原始对象内存。 |
| CAORS-218 | Compact Affine / SIMD / Double Precision / 批量优化的需求研究及测量建议。 | Research，不自动阻塞 Release。 |
| CAORS-219 | 独立 Math ABI Consumer、配置传播、Packed CPU Layout、跨模块 Build Info。 | GPU Packing / Shader Layout 归 Granit。 |
| CAORS-220 | 独立 Transform Consumer、受检 TRS/Affine 与数学转换。 | Gneiss Hierarchy / Keep World 归 Gneiss。 |
| CAORS-221 | 独立 Rigid Pose / Affine 数学 Consumer。 | Jolt 转换与模拟归 Gneiss。 |

### Consumer 契约覆盖

| 消费者任务 | Caors 阶段的独立验收范围 | 下游实际集成边界 |
|---|---|---|
| CAORS-230 GPU Core | 独立消费者使用实际 Caors Core/Memory/Identity/Target；验证编译、链接、配置与必要运行契约。 | Granit GPU Core 的真实 Backend 集成在 Granit 阶段。 |
| CAORS-231 Transfer | 独立消费者验证 Byte Storage、Backing、Budget、Writer、Source Consumed 与相关异步寿命。 | Granit Upload/Readback、GPU Completion 与 Mapping 在 Granit 阶段。 |
| CAORS-232 Graph Callable | 独立消费者验证 Callable、Executor、Jobs Graph/Run Binding 及失败/终态契约。 | Granit 实际 Command/Graph Callable 集成在 Granit 阶段。 |
| CAORS-233 Diagnostics | 独立消费者验证 Error/Report、Logger、Trace、Metrics 及适用代码寿命。 | Granit/Gneiss 诊断接入及旧设施退役在各自阶段。 |
| CAORS-234 Math | 独立消费者验证 GLM 配置、数学类型、Transform、Projection、AABB/Frustum 与适用 Meta/Codec。 | Granit GPU Packing/Depth State 和 Gneiss Hierarchy/Physics 转换分别由下游验收。 |
| CAORS-235 IO / VFS | 独立消费者验证 Buffer、Platform、Async、取消及后端终态所需的 Caors 能力。 | Gneiss IO/VFS/Provider 实现留在 Gneiss 阶段。 |
| CAORS-236 Asset | 独立消费者验证 Value、Path、Patch、Stable Type ID、Schema/Codec 与 Migration 基础。 | Gneiss Asset Manager、Cooker、Streaming 由 Gneiss 验收。 |
| CAORS-237 ECS | 独立消费者验证 Erased Storage、Callable、Jobs/Execution 的实际使用契约。 | Gneiss World、EnTT、Access、Structural Transaction 由 Gneiss 验收。 |
| CAORS-238 Scene / Prefab | 独立消费者验证 Value/Path/Patch、Schema、Stable Identity 与 Detached 数据能力。 | Gneiss Object Graph、Prefab Resolver、Override 与实例化事务由 Gneiss 验收。 |
| CAORS-239 Reflection / Editor | 独立消费者验证 Meta、Detached Schema/Plan、Generation 及代码寿命。 | Gneiss Editor、Inspector、Gameplay Schema Export 由 Gneiss 验收。 |
| CAORS-240 Physics | 独立消费者验证 TRS/Affine、Quaternion、Bounds 与 Rigid Pose 数学基础。 | Jolt、Body Identity、Simulation 与 Transform Binding 由 Gneiss 验收。 |
| CAORS-241 Cross-project | Caors 阶段汇总适用独立消费者、Namespace、Target、ABI 与公共契约证据。 | Granit/Gneiss 实际集成在各自阶段引用同一 ID 补充证据；不阻塞 Caors Release，不以替身测试声称真实集成通过。 |

### Release / Package 契约覆盖

| 任务 | 正式 Release 范围 | 关闭条件及边界 |
|---|---|---|
| CAORS-250 | CaorsBuild 纯 CMake 安装、SDK/Runtime 交付闭包、普通/离线源码包适用范围。 | Build Package 可独立消费；不要求五个独立归档。 |
| CAORS-251 | Source/Install Consumer、可重定位前缀、Export/Include/生成头、传递依赖及静态最终链接闭包。 | CaorsBuild 消费不要求 C++ 编译器；消费者不继承私有 Warning。 |
| CAORS-252 | Static/Shared/AUTO、宿主 BUILD_SHARED_LIBS 覆盖、ABI 与实际消费者。 | 明确区分 OFF 与未定义；按声明平台验收。 |
| CAORS-253 | Native/Web 平台矩阵、Emscripten、Node 与 Browser 宿主。 | 必需配置未执行不得通过；Node 不替代 Browser。 |
| CAORS-254 | No Exceptions 编译、正常运行、可恢复错误、取消及预期 Fatal。 | 编译通过不等于运行契约通过；Fatal 使用独立进程验收。 |
| CAORS-255 | 跨 DLL 身份、Allocator/资源/回调代码寿命、适用 Sanitizer 与并发压力。 | 与 019 共享证据，不重复实现基础设施。 |
| CAORS-256 | 正式 Public API / Target 示例独立编译运行。 | 示例通过不替代领域契约验收。 |
| CAORS-257 | Migration Guide：实际 API、Target、配置、行为及重新编译要求。 | 不承诺未确认的兼容 API。 |
| CAORS-258 | 完整版本 Release Gate：必需领域任务、消费者、平台、许可证原文/NOTICE、Manifest、文件摘要、可重建与适用行为证据。 | Future/Optional/Deferred/独立 Research 不自动纳入；发布仍需单独授权。 |

### B5 覆盖结论、研究边界与 Gate

- CMA01–48 均已找到原 CAORS 任务、消费者任务、下游领域验收或明确的 Research/非依赖边界；该映射是文档级入口，不表示数学实现、ABI、测试或 GPU/Jolt 消费者已经验证通过。
- CAORS-218 保持 Research；CMA19 Compact Affine 按需研究，CMA45 不强制 Double Precision，CMA46 不默认改变公开布局，CMA47 的批量优化以测量为依据。它们不自动成为 Release Gate。
- CAORS-219～221 在 Caors 阶段验证独立数学/ABI 消费者；实际 Granit GPU Packing、Gneiss Hierarchy/Physics 与 Jolt 集成分别在下游阶段验收。
- CAORS-230～241 使用真实 Caors 公共 API/Target 的独立消费者，不得用 Mock 替代 Caors 公共实现；真实下游集成不构成 Caors Release 的循环前置。
- CAORS-250～258 覆盖 PKG/CI/TST/EVD 及完整版本交付。CAORS-258 只纳入当前版本必需契约；Future/Optional/Deferred/Research 不自动阻塞。
- 本批新增的 Hard Dependency 为 CAORS-213 → CAORS-215；其余消费者关系按实际 Usage Requirements 条件化。覆盖关系、共享验收和阶段汇聚不自动形成 Hard Edge。
- 本批未新增或关闭 CAORS/JOB Task ID；没有改变现有任务分类。源码 HEAD、测试、平台、ABI、许可证原件与实际安装消费者仍需在正式实施中核验。
