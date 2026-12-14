<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 历史审计证据

以下为早期静态审计记录。任务依赖和当前分类见[全局计划](../../plans/caors/implementation-plan.md)。历史候选门禁不参与调度。

## 当时的只读审计记录
- 默认分支固定 commit `99db6521cfff3004f43a301811e7e816f4dafc9e`，完整路径树已读。发布验收记录 `docs/records/2026-12-13-v0-12-0-acceptance.md` 指向 v0.12.0 alpha 发布 commit `f224bbee63c69f790bf9c2928685843933b4432b`；Linux 6、Windows 4、Web 1、Stress 2 组通过为仓库记录，未独立复跑。
- CAORS-050：`include/caors/base/error.h` 仍为静态 ok、成员 succeeded/failed、bool 真为失败；`result.h` 仍为 succeeded/failed/has_value、bool 真为成功，已有自由 ok/fail。CCE45–49 的 API 差距已确认。规格：保留已有存储及错误分类，迁移查询和所有调用点，验证成功/失败、void、错误分类、异常配置、下游重编；不重写 result 存储。CAORS-063 验收消费者。
- CAORS-010：`cmake/caors_platform.cmake` 已有 source_location 检查和 Web shared/pthread 拒绝；Detection/Validation 分离及可复用探测尚需完整审计。
- Core/Memory/Jobs 其余路径存在仅为清单证据；未核验实现及测试，不关闭任务。

## CA-Audit-01：固定源码差距记录（部分）
基线 `99db6521cfff3004f43a301811e7e816f4dafc9e`；以下为源码及测试定义证据，未执行测试。
- CAORS-051/053/054/061：`include/caors/core/erased_storage.h` 与 `unique_function.h` 已读；保留现有实现，验收内联无异常迁移、堆地址稳定、候选失败保留旧对象、移动及析构、空调用、引用返回、Allocator/模块寿命及目标并发约束。失败才修复。
- CAORS-031：`include/caors/core/byte_buffer.h` 已读，已有共享不可变 Slice、保守 writable_alias_ Freeze、临时资源拒绝及失败保留契约；实现体与测试未读，不能关闭。032–037 保持待审计。
- CAORS-038/039：`include/caors/memory/memory_budget.h` 与 `tests/memory/budget/memory_budget_test.cpp` 已读。已有 move-only reservation、共享状态、零字节、溢出及八线程竞争测试定义；固定 limit、独立 used/limit 查询。扩展动态 limit 与一致快照，验收降额不撤销、超额拒绝正额度、并发接纳/释放/降额、零额度语义及边界；不重写 reservation。040–045 待审计。
- CAORS-016：根 CMakeLists.txt 已读，AUTO 在 BUILD_SHARED_LIBS 未定义时仍为 STATIC，与 C05 Native 默认 Shared 不一致；保留显式覆盖及 Web 限制，核验安装、独立/父工程、Native/Web 配置。
- 未关闭任何任务；未读实现体及完整 CI 映射，未运行构建。

## CA-Audit-01 第二批实现体证据
CA-Audit-01 第二批：已读 allocator.h、memory_block.h/.cpp、memory_budget.cpp、byte_buffer.cpp、byte_buffer_test.cpp（固定 99db6521cfff3004f43a301811e7e816f4dafc9e）。030–036、038–039 收敛为局部扩展/验收；未关闭任务。下一步 Execution/Async，同时保留 Core/Memory 未审计项及 CI 证据映射。
- memory_budget.cpp：固定 const limit、relaxed CAS、析构 fetch_sub；动态降额不得沿用 limit-current 下溢假设。038/039 联合验收，零字节申请保留。
- byte_buffer.cpp：默认资源且无 alias 时转移；等价但非同一资源复制；非等价资源非空 freeze 拒绝；空 freeze 清理；slice 零长度不保活。allocate_shared 控制块与数据分配分别统计。现有测试覆盖地址共享、暂存资源、alias 移动、扩容及切片寿命，未执行。
- memory_block.cpp：move assignment 先 reset 再接管，释放使用原 size/alignment/resource；allocator.h 使用 PMR，复制选择固定默认资源，move assignment 不传播。预算组合须先释放实际 block 再归还额度。
- 037/044 保持研究，040–043/045 待 Async/Integration 审计；052、055–060、062 及其余平台任务仍未完成逐契约核验。

## CA-Audit-02 源码证据（v0.201）
固定 99db6521cfff3004f43a301811e7e816f4dafc9e；读取 include/caors/async/{task,runtime,completion,when}.h 与 execution/executor_ref.h。上述分类为源码审计，不是运行验收；040–043、045、089–091 未关闭。Executor 默认可增长，严格容量需配置或证明上界。

## CA-Audit-02 第二批（v0.202）
CA-Audit-02 第二批：固定 99db6521cfff3004f43a301811e7e816f4dafc9e；已读 manual_executor、serial_executor、thread_pool、bounded_queue、timer_service、async/timer 头文件，timer_service.cpp、bounded_queue.cpp 选段、no_exceptions_probe.cpp、continuation_drain_test.cpp 前段。现有宿主批次、双层 permit、关闭后兑现、timer 预分配及锁外投递保留；正常取消/超时非异常路径仍有缺口。020/021、040–042、073/078/087/091 细化；未执行测试，未关闭任务。下一步 Jobs 专项；Executor 剩余实现与 CI 逐任务证据仍待核验。

### v0.204 审计记录

CA-Audit-03 第二批：阶段 A 原交付 JOB-000–009 全部归档（本轮新增 000–005、008 七项）；B–F 25 项待逐契约核验。历史证据不等于当前 HEAD 回归，未重跑测试。

### CA-Audit-03 第四批（v0.206）
Jobs：A 历史归档 10 项，B–F 25 项 Verify（本轮 D–F 14 项重新分类）；已定位专项测试及扩展性能记录，未执行测试，完整实现及证据映射待补。见 [Jobs Plan](../../plans/caors/jobs-implementation-plan.md)。

## CA-Audit-04 第一批（v0.207）
CA-Audit-04 第一批（固定 HEAD `99db6521cfff3004f43a301811e7e816f4dafc9e`）：已读取 identity/type_id.h、type_guid.h、meta/value/any.h、any_ref.h、value_ref.h、registry.h、registry_builder.h。现有 move-only any、显式 clone、可写/只读借用、拥有型 read、位置权限查询、独立 registry 与 freeze 应保留。type_id 是进程内身份，跨模块普通类型须显式绑定 shared_type_key；type_guid_traits 返回 guid，未证明存在目标独立 strong stable_type_id。CAORS-000/127/134/138 核验范围细化，不新增编号，不关闭任务。未运行测试；registry builder 完整发布、getter/setter 实现、Capability、模块寿命及残留 instance 符号待审计。

## CA-Audit-04 第二批（v0.208）
CA-Audit-04 第二批：固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`，读取 identity/type_declaration.h、meta/registry_ref.h、meta/type.h、meta/cap/contract.h、meta/cap/binding.h、meta/detail/property/make_property_ops.h 及 registry_builder.h 尾段。保留 registry_ref 共享冻结代、type 借用视图、同代检查、显式重新解析；Contract ID 为进程内 type_id，Binding 为 ops+data，不等于持久 Schema 或协议版本。值返回 getter 构造拥有 any，引用 getter 才提供借用入口；setter void/bool 不承诺领域事务。现有 type 声明、查询、登记仍使用 guid，目标 stable_type_id 强类型需协调迁移。CAORS-000/127/134/138 细化；未运行测试，未关闭任务。build 实现体、属性访问授权、模块寿命、Capability 测试与旧 instance 残留仍待核验。下一步 CA-Audit-05 Data/Serialization。

## CA-Audit-05 第一批（v0.209）
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`；读取 include/caors/data/{value,builder,identified_sequence,path,patch}.h 与 serialization/{data_schema,record_migration,plan_set}.h（value 尾部少量截断）。保留不可变 Value、结构化 Path、Patch/Inverse、Diff 工作额度、独立 Schema、相邻迁移及 Plan Set；Anchor 仍需扩展，稳定类型身份仍为 guid。Schema 编码不自动等于 canonical fingerprint；迁移回调须保活代码。CAORS-120–125/132/134/136–138 原表细化，未关闭任务；实现体、Codec、Writer、预算及测试待第二批。

## CA-Audit-05 第二批（v0.210）
固定源码 99db6521cfff3004f43a301811e7e816f4dafc9e。实际读取 value_format.h，value.cpp、patch.cpp、schema_document.cpp、value_json.cpp、value_messagepack.cpp、plan_io.cpp 的相关选段，以及 reference_graph_test.cpp、record_migration_test.cpp 的测试名称/部分断言。
- Value 结构 hash 使用 std::hash 与 size_t，不是持久 Hash；NaN 比较及 hash 已归一化。
- Patch 在局部 candidate 顺序执行，test_value 不生成逆操作，成功后逆序交付 inverse；原根不被修改。
- encode_schema 直接按 nodes() 顺序编码，含 root 下标与格式版本 1；不能直接作为逻辑等价 Schema fingerprint。需定义节点重编号、递归及不可达节点规则。
- value_format_limits 已有 bytes/nodes/depth/container/string/binary，深度上限 256；不等于总分配或 CPU 工作预算。ignore_unknown_fields 是跳过，不是保留；迁移测试已有未知字段拒绝断言，作者未知数据保留仍须明确实现边界。
- 引用扫描已有委托、unsupported、预算及循环/重复/未加载目标测试定义；复合地址及结构化路径仍待扩展核验。
- 未运行测试；仅源码选段和测试定义证据，不关闭任务。下一批 CA-Audit-06 Math/Diagnostics；剩余完整实现和证据映射归 CA-Audit-07。

## CA-Audit-06 第一批（v0.211）
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`。已读取 `include/caors/diagnostics/{logger,log_buffer,trace,counter}.h`、`math/config.h`、`integration/{math_serialization,execution_diagnostics,memory_diagnostics}.h`。Logger 为宿主持有同步入口，配置须静止；已有 lazy formatter、最低 severity、重入及失败计数。Log buffer 固定槽、均分文本、超限/竞争整条丢弃，宿主 drain；尚需结构化字段、路由 lease、截断、原因统计及关闭水位。Trace 为同线程完整区间，已有 scoped_zone、execution_trace；跨线程 span/session/buffer 需扩展。Counter 饱和，非多指标一致快照。Math 保留 GLM 配置检查及版本 1 record 注册。上述为头文件证据，未运行测试，未关闭任务；实现体、Math geometry、配置传播、测试与 CI 证据待下一批。

## CA-Audit-06 第二批：Math / Diagnostics 实现证据
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`。
- `include/caors/math/transform.h`：已有 TRS、受检分解、仿射逆、法线逆转置；分解拒绝非有限、退化及剪切超容差，负号归 X，重组逐列验证。领域层级事务仍由 Gneiss 管理。
- `include/caors/math/quaternion.h`：受检归一化、最短弧 nlerp；nearly_equal 为分量比较，独立旋转等价待扩展，不改变现有比较。
- `include/caors/math/projection.h` 前 11000 字符及 `tests/math/basic/checked_projection_test.cpp`：普通透视、无限远、正交、视锥提取；受检透视要求 far > near，反向正交边界测试不能证明 Reverse-Z 透视。保留现有接口，核验剩余实现后扩展，联合 Granit 深度状态。
- `src/caors/diagnostics/logger.cpp`、`sink_scope.h`：线程局部接收端链检测 A→B→A，异常配置捕获 formatter/sink 异常，饱和计数；buffer try_lock、容量及文本检查后复制，单消费者入口批次，锁外调用 sink 且队首槽保留至返回。现有静止期配置契约不等于并发 route 替换；不改变已确认扩展要求。
- 未执行编译或测试；AABB、完整 projection、Math 注册、Memory Diagnostics、CMake 和平台证据仍待核验，纳入 CA-Audit-07。无任务关闭。

## CA-Audit-07 第一批：执行入口与能力门禁
固定审计 SHA `99db6521cfff3004f43a301811e7e816f4dafc9e`；历史发布 SHA `f224bbee63c69f790bf9c2928685843933b4432b`，不得混同。分类不代表当前 HEAD 已通过测试。Implementation 含 Extend/Verify 的任务必须先验证实际缺口；Audit Pending 只允许读取和证据映射。Research 不默认承诺公共 API；Integration/Release 不重复实现生产能力。

| 工作类型 | 数量 |
|---|---:|
| Audit Pending | 0 |
| Implementation | 77 |
| Integration | 20 |
| Release | 9 |
| Research | 14 |
| Verification | 58 |
| 合计 | 178 |

Verification：固定源码、契约、现有测试、缺失断言、实际运行平台与结果；通过即归档，不强制改代码。Implementation：实际差距、范围/非目标、依赖、失败保证、验收、API 授权。每个批次可共享测试运行，但逐 ID 记录结论。

### 能力门禁候选（非冻结任务 DAG）
Hard：目标功能正确性必需；Conditional：选定配置或功能才必需；Optional：增强，不阻塞基础功能。以下 ID 为证据/实施映射，不表示整项任务均为前置。以实际固定 pin 的契约验收为准。

| 消费者 | Hard（实际使用的契约） | Conditional | Optional |
|---|---|---|---|
| GRANIT-002/003 GPU Core 构建接入 | 010/016/017 平台及 target；030/050/051/053/061 实际使用部分；230 消费 | 015/019 跨 DLL；018 Math | 完整 Async/Jobs/Meta/Diagnostics |
| Granit Transfer | 031 backing 寿命；231 消费；Granit 自身 GPU completion | 032–036 预算 backing/受控 writer 路径 | 零拷贝、动态预算等待 |
| Gneiss Headless（编号未冻结） | Core、Identity、211/220 TRS；实际使用 Jobs 时须验收基础 Run | 106/237 ECS Jobs；019 DLL | Granit、SDL、高级 Jobs |
| Gneiss IO/VFS | 030/031；070–080/086–088 中实际使用的异步契约；235 | 032–036 预算/Writer；Web 非异常路径 | GPU、完整诊断 |
| Asset/Scene/Editor | 120–138 中实际使用的逻辑身份、数据、Schema；236/238/239 | Anchor、Canonical、Migration 按功能启用 | 高级 Jobs、全局 Metrics |
| Rendering/Physics | 210–221 中实际数学契约；234/240；Rendering 依赖 Granit 实际 GPU 能力 | 213/215 Reverse-Z；多域调度 | 全部 Caors 任务 |

未通过门禁不得声称已验收；GRANIT-000、Gneiss 基线与 N9 核验后冻结逐任务 DAG。CAORS-100 只映射 JOB 证据；101–105 仅处理新增差距。

### 共享执行规格（保留原 ID）
| 原任务 | 共享范围 | 验收及非目标 |
|---|---|---|
| 010/015–019 | 平台、链接、ABI、依赖 | 父 target、安装消费、显式配置、DLL；不重建依赖管理器 |
| 032–034 | Budgeted Backing | 单次计费、最后释放、扩容失败回滚；不重写 Slice |
| 038–039 | Dynamic Budget | 降额不撤销、并发一致快照；不建全局预算树 |
| 055–059 | Owning Diagnostic | 有界采集、故障注入、卸载后读取；不替换 error |
| 090/105 | Scope-owned Jobs | 接纳前准备、取消竞争、真实终态、排空；不重复 Scope |
| 104/193 | Jobs Profiling | 节点/Run 区分、禁用开销；不重做 JOB-008 |
| 128/131 | Canonical Hash Sink Research | CAORS-128 的 Writer/Codec 审计结果供 CAORS-131 研究使用；无 Hard Edge，不形成 Release Gate，不默认新增 API 或格式 |
| 213/215 | Reverse-Z | 有限/无限远投影、剔除；Granit 深度状态在 Granit 阶段验收；不替换 Math |

每次执行仅选择明确授权的子范围，逐 ID 记录验收结论。共享批次不是新任务，也不自动关闭原任务。

## CA-Audit-07 第二批（v0.214）
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`，读取 include/caors/{core/owned_object.h,platform/build_info.h,memory/debug_tracking.h,integration/math_meta.h,integration/await_job.h}。052/216 转 Verification；015/102/196 转 Implementation（Extend / Verify）。debug_tracking 的 copy_live_allocations 在容量足够时复制记录，文本仍借用；for_each 在锁内调用，不能当作拥有型报告。await_job 通过 completion 观察终态，接纳失败 raise；不自动取消 producer。Math 注册已有固定 GUID 和可编辑属性入口，实际字段及测试待验。未运行测试，不关闭任务。剩余 Audit Pending 37 项；下一批继续 Environment、Error Report、Jobs Scope 等。

## CA-Audit-07 第三批（v0.215）
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`；实际读取 `include/caors/base/error.h`、`src/caors/base/error.cpp`、`src/caors/core/utf8.h`、`include/caors/meta/build_diagnostic.h`、`include/caors/serialization/error.h`、`tests/error/category_test.cpp`，并检索固定递归文件树。UTF-8 内部校验已有，Windows 转换及环境读取未证实；011/013/014 保留 Audit Pending，不能以文件名缺失证明功能缺失。现有 error 借用 category；build_diagnostic 可脱离 builder，但仍含 error、进程内 type_id 和 string_name，不等于可脱离 Runtime/模块的通用拥有报告。055–058 先检索等价实现再补差距，059/060 验收；分类名称不作为持久身份。未运行测试，不关闭任务。下一批检查 platform 环境实际实现、CMake target/GLM、跨模块及 Jobs Scope。

## CA-Audit-07 第四批（v0.216）
CA-Audit-07 第四批：固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`。读取根 CMakeLists.txt、vendor/CMakeLists.txt、src/CMakeLists.txt 的链接选段、cmake/caorsConfig.cmake.in、platform/system_info.h/.cpp、integration/math_identity.h、glm_contract_test.cpp、installed_package/math_identity_component/{game,peer}.cpp。017–019 转 Verification；已有依赖复用及精确版本检查、GLM INTERFACE 宏传播和安装按组件加载；不证明完整 ABI 或 Caors 自身父 target 复用。数学 GUID 声明测试不等于 Native ID 跨 DLL 测试。system_info 仅页大小及处理器数量，未完成全仓符号检索，011/013/014 保留 Audit Pending。016 保留既有 AUTO 差距。未运行测试，无任务关闭。剩余 Audit Pending 27，Verification 46；下一批多预算、Jobs Scope/Failure/Budget/Profiling。

## CA-Audit-07 第五批
CA-Audit-07 第五批：固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`，读取 memory_budget.h、scheduler.h、graph.h 相关定义、await_job.h。043 转 Verification；090/101/103/104/105 转 Implementation（Extend / Verify）。CBE29–30 与 CJI26–58 保留；090/105 共享实施，104/193 共享观测证据；JOB-006/008 历史归档不重复，JOB-011 仅共享 Binding 证据。现有动态节点预算、推进节点预算及 driver 席位不等于内存预算。未读取完整 scheduler 实现或运行测试，先核验再修改，不关闭任务。剩余 Audit Pending 21，Implementation 72，Verification 47。

CA-Audit-07 第六批：固定 SHA `99db6521cfff3004f43a301811e7e816f4dafc9e`，读取 include/caors/{math/geometry/aabb.h,math/geometry/frustum.h,memory/tracking.h,diagnostics/trace.h,integration/execution_diagnostics.h,data/path.h}。126/190/192/193/215 转 Implementation（Extend / Verify，先核验差距）；170/194/214 转 Verification。197/198 保留 Audit Pending，未检索完整 Export/Adapter。当前 AABB 默认零尺寸非空，transform_aabb 要求有限仿射；frustum classify 为保守六面分类。memory_statistics 已有当前及峰值，不能推导多指标原子快照。未运行测试，不关闭任务。剩余 Audit Pending 13，Implementation 77，Verification 50；下一批 000–007、011/013/014、197/198。

## CA-Audit-07 第七批（v0.219）：初步分类完成
固定审计 SHA `99db6521cfff3004f43a301811e7e816f4dafc9e`；读取 docs/reference/diagnostics.md、docs/plans/greenfield/diagnostics-events.md、include/caors/platform/config.h、docs/records/2026-12-13-v0-12-0-acceptance.md。000–005/007/013 转 Verification；006/011/014/197/198 转 Research。Diagnostics reference 仅证明同步 sink、buffer、zone、counter 与可选观察器的公开契约；未证明 Export 或外部 profiler 已实现或缺失。Environment 未完成全仓符号检索；Research 不授权生产代码变更，确认缺口后沿原 ID 重分类。发布记录对应 f224bbee63c69f790bf9c2928685843933b4432b，Linux 6、Windows 4、Web 1、Linux Stress 2 组历史通过，非当前 SHA 重跑。未执行测试，无任务关闭。178 项分类完成：Implementation 77、Verification 58、Research 14、Integration 20、Release 9、Audit Pending 0。分类完成不等于审计证据齐全。下一批按实际证据归档、共享验收批次及逐任务 DAG 核验；不得将 Research 当作已解决缺口。

## CA-Audit-07 第八批（v0.220）
重新读取 v0.219 三项目实施计划；直接修订门禁候选和共享规格。未获取新源码或测试证据，178 项分类不变，JOB 10 历史归档/25 Verify 不变。本轮不关闭任务。下一批按固定版本实际测试证据核验可归档项，补齐逐任务依赖。

## CA-Audit-07 第九批（v0.221）
固定 SHA `99db6521cfff3004f43a301811e7e816f4dafc9e`，完整读取 tests/core/foundation_storage/{erased_storage_test,storage_test}.cpp、tests/memory/allocator/allocator_test.cpp、tests/memory/memory_block/block_test.cpp。030/051/052/053/061 收窄剩余验收；测试定义不是运行通过证据，未关闭任务。下一批核验 031/054/060/210/211/214 及 JOB 专项证据。

## CA-Audit-07 第十批（v0.222）
固定源码 `99db6521cfff3004f43a301811e7e816f4dafc9e`。完整读取 byte_buffer_test.cpp、category_test.cpp、allocation_test.cpp；math_test.cpp、glm_contract_test.cpp 仅测试名称及相关断言选段。CAORS-031/060/210/211/214/103 原任务细化；054 未取得新证据，保持原范围。JOB-030–033 共享 joined 故障扫描，其他 JOB 仍保留原验收。未执行测试，不关闭任务；下一步以固定版本实际验收清单和 F01 为主，不继续无限重复静态审计。
