<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 实施与验收记录

本目录维护实际执行、验收与历史审计证据；当前 API、方向与任务状态分别见
[文档中心](../README.md)、[路线图](../roadmap.md)和[计划索引](../plans/README.md)。
性能测量继续存放在 [benchmarks/results](../../benchmarks/results/README.md)。

- [资源、资产与 IO 移除记录](2026-11-27-application-modules-removal.md)。

## 基础库演进

- [作业扩展专项复验](2026-12-15-jobs-verification.md)逐项记录 JOB-010–054。

- [基础库分批集成验证](2026-12-15-foundation-integration.md)汇总受测提交、主线合并和工作流。
- [v0.13.0 发布验收](2026-12-15-v0-13-0-acceptance.md)记录基础库版本交付。
- [基础库主线验收](2026-12-15-foundation-acceptance.md)汇总平台、独立消费者、离线交付与未覆盖范围。
- [公共 API 复核](2026-12-15-public-api-review.md)记录日志调用、候选名称和仍需明确的接口边界。

- [缓冲、预算与外部交付本地验收](2026-12-14-buffer-budget.md)覆盖内存资源、等待竞争及单消费者交付。

- [首批接口迁移与验证](2026-12-14-foundation-contracts.md)覆盖命名空间、状态查询、独立构建模块及领域回归。

- [M0 基线审计](2026-12-14-foundation-baseline.md)记录 v0.264 规划对应的源码、消费者探针、任务依赖和验证边界。

## Jobs

- [v0.12.0 发布验收](2026-12-13-v0-12-0-acceptance.md)记录跨平台检查、源码归档与下载复核。

- [v0.11.0 发布验收](2026-12-12-v0-11-0-acceptance.md)记录最终提交的跨平台、归档和公开下载验证。

- [JOB-000 现有源码审计](2026-12-09-jobs-source-audit.md)覆盖图的接纳、执行与排空，列出 CJ 契约差距和 JOB-001 测试清单。
- [Jobs 基线测试前置验收](2026-12-09-jobs-baseline-preflight.md)记录线程池故障栈、修复和本机矩阵。
- [JOB-001 自动驱动行为基线](2026-12-09-jobs-behavior-baseline.md)记录接纳、重提、通知与排空的测试，以及下一步要处理的存储和析构问题。
- [JOB-002 节点执行核心](2026-12-09-jobs-execution-core.md)记录两条驱动入口共用的执行路径、终态工作区回收与锁外析构验证。
- [JOB-004 同步执行](2026-12-12-jobs-inline.md)记录指定图独占执行和嵌套调用的 Windows/Web 验证。
- [JOB-003 手动调度](2026-12-09-jobs-manual-drive.md)记录无 Executor 接纳、逐帧预算、跨模式 Busy 和 Async 恢复验证。
- [JOB-005 定向推进](2026-12-12-jobs-targeted-pump.md)记录单次运行的预算、归属校验、句柄替换和自动轮次排空验证。
- [JOB-006 接纳回滚与运行一致性](2026-12-12-jobs-admission-consistency.md)记录图句柄重入、MSVC Debug 分配失败和 Windows/Web 的逐点注入结果。
- [JOB-007 Windows 与单线程 Web 阶段验收](2026-12-12-jobs-platform-acceptance.md)记录全量 CTest、安装包迁移、浏览器验证和 Linux 缺口。
- [JOB-009 功能分支源码候选](2026-12-12-jobs-source-candidate.md)记录归档身份、解包后的安装消费与主线发布前缺口。

## v0.10.0 架构原型

- [P00 组件消费与共享 Runtime 实验](2026-12-06-greenfield-p00.md)记录链接拓扑、依赖反例与旧 Map 键对照。
- [P01 宿主全局分配函数重入对照](2026-12-06-greenfield-p01.md)记录各平台的宿主委托、插件私有堆、跟踪表回滚和观察器重入。
- [P02 插件私有堆与嵌套容器传播](2026-12-06-greenfield-p02.md)记录同体系传播、跨堆移动、失败回滚及混用对照。
- [P03 两个插件的原生类型编号对照](2026-12-06-greenfield-p03.md)记录名称驻留基线、模块域、共享登记冲突、卸载重载与基础标量自动共享。
- [P04 插件卸载与代码寿命](2026-12-06-greenfield-p04.md)记录显式静止期与分类凭证的对照，以及旧代计划和在途任务对卸载的影响。
- [P05 续体预约、排空与协程寿命](2026-12-06-greenfield-p05.md)记录满队列恢复、取消、帧分配、交错压力及成本对照。
- [P11 虚拟内存尾部操作的部分失败](2026-12-06-greenfield-p11.md)记录 Windows、Linux 的页权限、回收和整段释放，以及 Web 的降级结果。
- [v0.10 基础模块集成验证](2026-12-07-foundation-integration.md)记录七个实现 PR 的共同构建与游戏侧安装消费。
- [Meta 与序列化接口退役核对](2026-12-08-meta-serialization-retirement.md)记录内部清理、公开候选及调用依据。
- [v0.10 模块边界核对](2026-12-08-v010-module-audit.md)对照 16 个模块与九个适配器的源码、安装组件、消费验证与本版取舍。
- [P12 浮点存档与标签补丁](2026-12-07-greenfield-p12.md)记录两种格式的位模式和错误分支的回滚。
- [P14 对象所有权与缓冲冻结](2026-12-07-greenfield-p14.md)记录冻结时的复制条件与多态对象的依赖。
- [P19 名称驻留预算与 GUID 取熵失败](2026-12-07-greenfield-p19.md)记录预算竞争、碰撞和随机源失败的结果。
- [P13 槽位句柄与内存池基线](2026-12-06-greenfield-p13.md)记录容器编号冲突、槽位退休、插入失败与全空 chunk 的回收。

## Foundation 实施

- [M08 仓内契约与平台复验](2026-12-05-foundation-m08.md)按 P01–P12 对照测试和实测平台。
- [旧 Tasks 退役验收](2026-12-05-tasks-retirement.md)记录公开 Async、取消后的 DLL 卸载顺序、安装包及 Web 消费结果。
- [Async 与 Jobs 本机验收](2026-12-05-async-jobs.md)记录任务组合、静态图、并发与 Web 宿主驱动。
- [P09 协程帧验收](2026-12-05-async-frame.md)记录父子帧所有权、跨 DLL 恢复和 Web 深层转移的实测结果。
- [定时器验收](2026-12-05-execution-timers.md)记录到期与取消竞争、关闭后的投递和 Web 分批轮询。
- [执行上下文验收](2026-12-05-execution-context.md)记录宿主与 DLL 观察嵌套任务、worker 隔离及 Web 轮询恢复的结果。
- [串行执行器验收](2026-12-05-serial-executor.md)记录多生产者顺序、共享 worker、分层续体许可和 Web 轮询结果。
- [有界线程池验收](2026-12-05-execution-thread-pool.md)记录多 worker、预留续体、排空、安装包与 Web 平台结果。
- [手动执行器首次验收](2026-12-05-manual-executor.md)记录有界队列、续体、关闭竞争与共享库消费结果。
- [Base 内存、Core 生命周期与不可变值验收](2026-12-05-foundation-base-core-value.md)记录跨 DLL 释放、并发预算、补丁原子性和旧 DOM 调用方核对结果。
- [Math 仓内验收](2026-12-05-foundation-math.md)记录公开头、几何、注册、格式和独立消费者的验证结果。
- [原生记录与不可变值链路](2026-12-01-foundation-value-serialization.md)记录本机集中编译范围及待运行项。

- [M01 实施记录](2026-12-01-foundation-m01.md)记录正式 Runtime 的迁移与验证。
- [M00 基线审计](2026-11-30-foundation-m00.md)记录文件盘点、Gneiss 边界、基线和原型实测。
- [M00 公共声明与仓内调用点](foundation-m00-api.md)按源码位置追踪消费者、迁移条件和未决入口。

## 设计导入

- [Foundation v0.12 设计导入](2026-11-30-foundation-design-import.md)：来源、文件映射和文档检查，仅为规划证据。

## 版本验收

- [v0.10.0 完整架构调整源码发布验收](2026-12-08-v0-10-0-acceptance.md)
- [v0.9.0 Foundation 源码发布验收](2026-12-06-v0.9.0-acceptance.md)

- [v0.8.0 发布验收](2026-11-30-v0.8.0-acceptance.md)：最终提交验收、alpha 源码发布及公开下载复核通过。

以下为对应提交和版本的历史证据；已移除能力不代表当前工作树仍提供。

- [宿主资源键加载与独立运行原型](2026-11-21-host-key-loading.md)：宿主键管线及无 IO 原型通过平台验证；动态依赖等待图原语已补充，状态机接入与后续迁移待完成。

- [普通资源对象的所有权与异步交付](2026-11-21-plain-resource-objects.md)：P1 所有权解耦首批，支持无资源基类对象；宿主 Key 管线尚未实现。

- [宿主资源核心编译边界基线](2026-11-21-resource-boundary-baseline.md)：无 IO 头的 loader/缓存/请求模板编译通过，数据库与装配耦合已固定；独立链接和运行尚未实现。

- [同步存储职责收缩](2026-10-31-sync-storage-boundary.md)：同步、异步与旧路由职责分离，共享存储、插件、安装及 Linux/Windows/Web 验收全部通过。

- [文件服务直接绑定与配置消费](2026-10-31-service-source-binding.md)：工程按名称拥有来源适配，解绑清理 GUID，异步配置复用服务；本机、三类平台及 PR 范围复核通过。

- [统一文件服务](2026-10-30-file-service.md)：服务统一挂载与访问、批次继承配置、自动关闭范围读取，本机及平台验收通过，含 GCC 声明歧义修复。

- [资源后端快照迁移](2026-10-23-resource-backend-snapshots.md)：快照及字节读取直接使用 backend_location，新 VFS 传输桥删除；本机及 Linux/Windows/Web 平台验收通过。

- [VFS 路由独立](2026-10-22-vfs-independent-routing.md)：新路由及普通访问脱离旧文件系统，本机及 Linux/Windows/Web 验收通过；后续范围按职责收敛计划推进。

- [IO 重复公共请求入口删除](2026-10-22-io-legacy-api-removal.md)：五个旧函数无别名移除、私有头退出安装包，本机与 Linux/Windows/Web 验收通过。

- [VFS 可写文件句柄](2026-10-22-vfs-writable-file.md)：统一 open 的权限/创建选项与范围写入，本机及四类远端验收通过，兼容退出仍延期。

- [VFS 整体操作与消费迁移](2026-10-22-vfs-operations-migration.md)：整文件写入、元数据、新来源与兼容头隔离，本机及四类远端验收通过，整体迁移未完成。

- [VFS 统一只读入口](2026-10-22-vfs-read-context.md)：vfs/backend/io_context/file/request 主线与共享读取编排，本机原生/Web/安装通过，整体迁移仍实施中。

- [三类日常资源请求接口迁移](2026-10-22-three-request-api.md)：合并 reload/refresh、特殊调度转 group、修复来源快照基准；新代码远端验收待完成。

- [统一资源请求入口收口](2026-10-22-single-load-entry.md)：移除 manager/database 同步加载与双注册槽，本机原生、安装和 Web 通过，远端验收待完成。

- [默认 JSON 工厂异步迁移](2026-10-22-json-factory-migration.md)：统一 JSON loader 名称与默认工厂，原生、安装和 Web 通过，旧同步入口退出及远端验收待完成。

- [异步字节读取协议](2026-10-22-byte-reader-protocol.md)：reader/VFS/JSON 显式异步接入，本机原生、安装与 Web 通过，默认工厂迁移及远端验收待完成。

- [统一 loader 协议](2026-10-22-unified-loader-protocol.md)：统一异步入口与显式同步适配，本机原生/Web/浏览器/安装通过，远端验收待执行。

- [资源核心与来源适配边界](2026-10-22-resource-source-boundary.md)：第二批 provider 边界迁移，本机原生/Web/安装通过，远端验收待执行。

- [加载快照解耦原型验证](2026-10-22-load-snapshot-prototype.md)：首批快照/工程装配迁移，原生矩阵、Web、安装与压力验证通过。

- [IO 与资源 API 整理基线](2026-10-22-io-assets-api-baseline.md)：迁移清单与现有宿主/VFS 路径本机基线，新架构尚未实现。
- [v0.7.0 发布验收](2026-10-21-v0.7.0-acceptance.md)：独立平台 alpha 源码最终提交验收与公开下载复核通过。
- [Emscripten 平台实施与验收](2026-10-20-emscripten-integration.md)：v0.7.0 开发与真实验证状态。
- [Emscripten 兼容性评估](2026-10-20-emscripten-assessment.md)：当前 main 复现、Granit 参考和限制。
- [v0.6.0 发布验收](2026-10-20-v0.6.0-acceptance.md)：最终提交验收与公开制品复核通过。
- [第三方依赖缓存迁移](2026-10-20-dependency-source-cache.md)：v0.6.0 缓存迁移与跨平台集成验收记录。
- [v0.5.0 VFS 后续开发](2026-10-20-v0.5.0-vfs-followups.md)：已发布并完成公开下载复核；最终跨平台验收通过，固定 Linux 性能复验延期。

- [v0.4.0 统一 VFS 开发](2026-10-19-v0.4.0-async-vfs.md)：已发布并复核，记录路由、异步读取、最终 CI 与源码下载证据。

- [v0.3.0 异步 loader](2026-10-19-v0.3.0-async-loader.md)：已发布 alpha 源码，最终验收与公开下载复核通过。

- [v0.2.0 宿主集成](2026-10-19-v0.2.0-host-integration.md)：正在执行，尚未完成版本验收。

## 当前整理记录

- [2026-10-19 文档物理目录与命名整理](2026-10-19-documentation-layout.md)：完成目录归类，取代前次保留平铺结构的决定。

- [2026-10-19 文档职责与唯一维护入口审查](2026-10-19-documentation-audit.md)。

## 历史审计与验证

- 基础库规划 v0.264 的[仓库基线](history/caors-design-baseline.md)与[早期静态审计](history/caors-design-audit.md)供追溯，当前任务见[实施计划](../plans/caors/README.md)。

- [2026-08-04 内存域调用点审计](2026-08-04-memory-domain-audit.md)：重构前归属与风险基线。
- [2026-07-30 至 2026-08-05 Linux 验收历史](history/2026-08-05-linux-validation-history.md)。
- [路线图及专题规划整理前基线](history/2026-10-19-roadmap-baseline.md)：保留原完成清单和未来措辞。
- [未记录执行日期的 API 边界扫描摘要](history/api-boundary-scan-undated.md)：缺少提交与环境，不作当前验收证据。

## 验收证据的既有入口

以下计划仍保留迁移验收摘要和 CI 链接，后续新增详细执行记录写入本目录，避免复制旧证据：

- [Tasks/Asio 收尾验收](../plans/asio-task-redesign.md#2026-10-19-收尾验收)。
- [Resources/Assets 协程收尾验收](../plans/resource-coroutine-pipeline.md#2026-10-19-收尾验收)。

`history/` 只保存旧状态，不定义当前行为或当前待办。日期未知的旧记录须如实标注，不补造验证时间。
