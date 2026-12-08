---
document_id: caors.greenfield.consistency-review
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 总体一致性审查 v0.07

## 1. 审查范围与结论

基线为 v0.04 ZIP 的六份活动文档；本轮补齐剩余十二模块的候选详细设计。16/16 模块已有设计覆盖，不等于接口冻结或工程验收。审查结论：总体方向可保留，设计级有条件通过；阻塞性原型及未决契约关闭前，不批准全面实施。

## 2. 跨文档问题与处理

| ID | 问题及来源 | 本版处理 | 状态 |
|---|---|---|---|
| R01 | 架构 §23.1 Memory 粗粒度表与 Memory §2 细表名称不同 | 明确粗表为外部上限，细表为内部权威；统一 bootstrap 归属 | 文档收口 |
| R02 | 架构 §23.2 unique_ptr 与 owned_object 重叠 | 不新增 Core unique_ptr 公共类型；STL 或 owned_object | 候选收口 |
| R03 | 契约 ID 允许 Runtime 身份但名称不能证明类型相等 | 模块域 token + 显式共享登记，不承诺自动跨 DLL 相等 | 阻塞原型 |
| R04 | OWN 冻结与 byte_buffer 可写别名 | 冻结复制或证明无别名 | 候选收口 |
| R05 | CON 续体投递失败与关闭竞争 | 预约及协作取消，已接纳续体排空 | [P05 已验收](../../records/2026-12-06-greenfield-p05.md) |
| R06 | Data 数值与格式表达能力 | 类型敏感相等、f32/f64、特殊浮点与 Tagged；JSON profile 明确拒绝不可无损值 | wire grammar 待定 |
| R07 | Math traits 在多个适配器重复定义风险 | math_identity 单一声明源，允许精确适配器边 | 文档收口 |
| R08 | 注册数据与模块代码的寿命 | [宿主在安全点收回使用者](contracts.md#宿主卸载插件) | [P04 已验证](../../records/2026-12-06-greenfield-p04.md) |
| R09 | CNT 嵌套传播与标准 alias swap | 保留 v0.04 前置条件及构造传播验证 | 阻塞原型 |
| R10 | Base Result 跨态异常安全尚未收口 | 先限制跨态赋值到可证明安全类型；具体约束原型确定 | 待验证 |
| R11 | Platform VM 部分提交/释放失败 | 不虚报强保证；记录真实状态，显式失败 | 待验证 |
| R12 | Runtime facade 可能隐藏非法依赖或传播 GLM | 独立编译目标及消费测试，聚合不等于裁剪 | 阻塞原型 |
| R13 | Bootstrap 可能经替换 global new 递归 | 明确宿主不得回调 CAORS；不满足则独立 OS 后端 | 阻塞原型 |
| R14 | Data 深度限制不自动保证析构栈安全 | 限深或迭代回收须验证 | 待验证 |

## 3. 依赖与生命周期审查

顶级白名单从架构 §4 提取并进行拓扑排序；无环仅证明声明图。Memory 细表、Core、Data、Meta、Serialization 与 Integration 关键组件方向另行检查。实际 include、模板特化、链接符号仍无证据。禁止 Base→Memory、Memory→Containers/Identity/Core、Platform→Memory、Data→Meta、Meta→Serialization、Execution→Jobs/Async、底层→Diagnostics/Integration。Math 的 GLM 依赖不传播非数学消费者。

生命周期必须独立于源码图验证：宿主停止接纳→请求取消→收口已接受任务及预约→解除订阅并排空在途回调→释放对象、Plan、Registry ref→销毁资源→卸载提供代码。此顺序是约束集合，不是所有宿主唯一固定顺序；实际按所有权图逆序。禁止 worker 等待自身，禁止持锁调用外部回调。Arena reset 之前对象析构；observer 上下文在最后回调之后释放；共享 Data 节点和 buffer 资源长于最后引用。

## 4. 模块覆盖与验收门槛

| 领域 | 设计证据 | 工程证据 |
|---|---|---|
| Base/Platform | B/P 契约、能力降级 | Result 异常、VM、平台矩阵 |
| Memory/Containers | M/C 契约、内部白名单 | bootstrap、allocator、OOM、资源寿命 |
| Identity/Core | I/K 契约、唯一所有权 | 跨 DLL、SBO、擦除析构 |
| Data/Math | D/MATH 契约 | golden、patch、浮点、GLM 隔离 |
| Diagnostics/Events | O/E 契约 | 重入、注销、批次、丢弃 |
| Execution/Async/Jobs | X/A/J 契约 | 关闭竞争、续体、DAG、Web |
| Meta/Serialization | R/S 契约 | 冻结代、离线格式、迁移、恢复 |
| Integration | G 契约 | 单适配器消费、跨模块寿命 |

所有工程证据尚未取得。性能阈值不得凭空确定；需要真实宿主负载与 STL/PMR 基线。没有实施任务、工期或仓库修改。

## 5. 进入实施规划前的决策门

P0：显式共享类型登记、bootstrap、allocator 嵌套传播、续体预约与关闭、DLL lease/卸载、组件链接隔离。P1：Result 跨态约束、VM 错误恢复、Data wire profile、slot_map 域、池策略、数值/数学约定。P2：按需求确定 stable_vector、work stealing、Binary 格式、动态 observer 注销。P0 先获得可复现原型证据；P1 明确契约或推迟相关功能；P2 不阻塞基础设计。此为审查门槛而非实施排期。

## 6. 审查限制

本轮为文档级审查；新增详细设计是候选语义规格，不是完整可编译 API。未重新审计仓库、未编译、未测试、未测量。不能将候选标记为 accepted。所有设计修改须经用户确认及原型验证。


## 7. v0.06 后续验证入口

本报告保留 v0.05 文档级审查结论，并非重新执行审查。见[原型计划](prototype-validation-plan.md)与[Codex 指南](codex-review-guide.md)。所有工程证据仍待取得。

## v0.07 定向复审
| ID | 问题 | 处理 |
|---|---|---|
| R15 | Data Tagged 与浮点遗漏 | ADR-001，文档修订；P12 待验证 |
| R16 | Capability 过度身份协议 | ADR-002，撤回 GUID/版本；P03 待验证 |
| R17 | 续体预约误列新增 | ADR-003，以现有实现为基线；证据见 [P05 记录](../../records/2026-12-06-greenfield-p05.md) |
本轮仅定向复审，未重新进行全量源码审计或工程验证。
