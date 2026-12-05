---
document_id: caors.foundation.consolidated.caors-core-design
version: "0.12"
design_status: accepted_target
implementation_status: not_started
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-11-30
source_documents: 2
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Caors Core Design — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：Core 所有权、存储、Callable、Signal、Buffer、Resource Budget，以及不可变 Value / Path / Patch / Diff。

## 阅读导航

1. [Core 所有权、Callable、Signal、Buffer](#专题-01core-所有权callablesignalbuffer) — `caors-core-v0.03.md`
2. [Immutable Core Value / Patch / Diff](#专题-02immutable-core-value--patch--diff) — `caors-value-v0.01.md`

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。


---

## 专题 01：Core 所有权、Callable、Signal、Buffer

*来源：`caors-core-v0.03.md`，保留原始决策编号与验收条件。*

## Core 重构设计 CC01–CC21

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

### 所有权
memory_block 拥有裸内存，非对象；erased_storage move-only、无 TypeID/cast，emplace/reset/data；SBO 32B 候选，大小/对齐合适且 nothrow move/destruct 才 inline，否则 heap，拒绝抛析构；移动 inline 改地址，heap 只转 owner。owned_object<T> move-only、heap-only、稳定原生地址，make_owned/make_owned_as；保存实际对象地址、调整后的 Base view、真实 destroy ops，支持不可移动对象、多重继承、非虚析构 Base。无任意 adopt/release/clone、自定义 deleter policy、arena owner；普通场景 std::unique_ptr。Meta Any 复用 erased_storage，支持 SBO/Heap，不保证移动后地址稳定；统一使旧借用失效。

### Callable / Handle
unique_function<R(Args...)> move-only owning、复用 erased_storage、支持 mutable/move-only callable、空调用 Fatal、异常传播；noexcept signature 候选，非完整 C++23 cv/ref 复制。delegate 非拥有、轻量、拒绝临时 callable，调用者保证寿命；跨 DLL ops 代码必须存活。basic_handle<Tag,Rep=uint64> 0 null、强类型、非拥有、不验证对象存活、不持久化；领域定义 generation/owner/index，slot_map 延后。

### Signal
同步有序、单执行域、不可复制移动，默认 owning unique_function，delegate 可显式借用；sink 仅订阅权限、借用 signal。connection 手动断开，析构不自动断开；scoped_connection RAII；弱控制状态，signal 销毁后安全失效。支持自身/其他断开、disconnect_all，未执行者跳过；新增下次派发；禁止销毁正在 emit 的 signal；异常传播并恢复内部状态。最新 CC14 允许嵌套 emit（覆盖 Gneiss F07 禁止同 signal 重入）；嵌套为新轮次，观察已提交变更，具体可见性与稳定 callable 存储需验证，避免 connect 导致当前 callable 被搬移销毁。

Events 保留单线程的 `events::dispatcher`，用 Core Signal 按事件类型同步派发。宿主显式调用 `update()` 或 `update<E>()`，决定派发时机和帧阶段。

### Buffer / Budget
byte_buffer move-only、reserve/resize/resize_uninitialized/append/view/size/capacity/clear；未初始化区域写完才能读/发布。shared_byte_buffer 不可变共享长期堆、slice 边界溢出检查；freeze 消费 mutable owner，禁止继续使用可写别名，全部字节初始化；仅兼容长期堆零拷贝，短寿命 resource 显式复制。resource_budget 并发非阻塞 try_reserve，move-only reservation RAII 归还，控制状态共享可超越 budget owner；不负责等待/淘汰/优先级。

### 其他
Dynamic Library RAII open/find_symbol，宿主保活代码，不是 Plugin Manager；Web 无等价 native loader。spdlog/fmt、Tracy 可选候选，Base Fatal 独立，音频 RT 不调用普通日志。PCG32 显式随机流，无全局 gameplay random，GUID 随机独立。

### 迁移
Objects manager/index/ref/object_base 逐步移除或领域化；owned_value→Meta Any；tasks::task→unique_function；Events delegate/signal/sink/connection→Core；保留裸 memory_block。旧依赖全部迁移后再删除。CT01–22 见 validation。

### MR15 补充
Core storage_ops 包含 size/alignment/destroy noexcept、可选 copy_construct、relocate_nothrow。显式复制构造不意味着 Owner 可隐式复制；relocate 要求非重叠存储，构造目标并结束源寿命，不任意 memcpy。Any SBO+Heap 已由用户确认，见 meta-any。

---

## 专题 02：Immutable Core Value / Patch / Diff

*来源：`caors-value-v0.01.md`，保留原始决策编号与验收条件。*

## Core Value / Patch 重构设计 CV01–CV20（含 R06-07A 勘误）

目标契约，未实施。依据 Gneiss core-refactoring v0.10 现行章节、meta-refactoring v0.07 §6、serialization-refactoring v0.06；历史附录的 property_id 已失效。

### CV01–04 模型与所有权
Core 不依赖 Meta。meta::variant 由 value 替代；meta::value 的动态调用用途待 R06；Any/Ref 保留原生语义，Argument 保留值类别。13 kinds：null, boolean, int64, uint64, float32, float64, guid, string, binary, record, sequence, map, tagged。无独立数学、引用、Set、Optional kind。Value 可复制/移动/赋值，payload 深度不可变，无可写子引用；共享长期堆，标准 shared_ptr<const payload> 候选；path-copy 重建祖先，连续容器复制不保证 O(log N)。

### CV05–09 结构
Record 可选 type GUID（nil 无类型），字段为拥有型 string name + value，名称唯一、按字节规范排序，未知字段/类型允许。禁止 property_id、Property GUID、驻留编号；Meta 使用稳定 string_name，外部未知字段不 intern。C++ 成员名、显示名独立；逻辑名称变更须迁移数据、Patch、Prefab Override。Map 与 Record 不同：key 仅 bool/int64/uint64/string/guid，严格 kind，规范排序、拒绝重复。Sequence positional 或 identified，全有或全无身份，空序列保留模式；GUID 非 nil、序列内唯一，重排不变，复制/恢复可保留，普通新建使用新身份。原生 identified_sequence<T> 是独立可变容器候选。Tagged global_tag{guid id} 或 scoped_tag{guid domain,uint32_t id}，GUID 非 nil，局部 ID 可零；未知 tag、null/嵌套 content 合法。分支不使用运行时 type_id 或 variant index。

### CV10–12 构建与相等
record_builder/sequence_builder/map_builder 可变，build() && 验证后发布；临时 Resource 不逃逸。record insert/set/erase(string_view name, ...) 拥有名称；insert 拒绝重复，set/erase 要求存在。严格结构相等，kind 不隐式转换；同 kind NaN 相等，±0 相等，Hash 一致；Record/Map 按规范键，Sequence 顺序及身份参与比较，Tagged 比较完整 tag。hash_value 不承诺跨进程稳定；持久摘要使用版本化规范编码+SHA256。checked numeric conversion 拒绝越界、精度损失、小数转整数、NaN/Inf 转整数；bool/string 不隐式转数值；具体浮点边界与错误类型待验证。

### CV13–17 Path / Patch / Diff
property_step{string name}、index_step{size_t index}、identity_step{guid identity}、key_step{value key}、tagged_step{value_tag tag}。空路径根；严格匹配位置及完整 tag，不自动创建或切换分支；Meta Path 独立执行，仅共享基础 step。read_path 返回拥有 value；replace_path 仅替换存在位置。Patch 八操作：replace、record_insert/remove（拥有名称）、sequence_insert/remove/move、map_insert/remove。顺序执行候选，全部成功才返回新根；失败原根不变。apply_patch_with_inverse 返回 output + inverse，逆序恢复实际旧数据，仅保证对应输出状态。diff 确定性且 apply(before,diff(before,after))==after；不要求最小，record 按名称、map 按 key、positional 按位置、identified 按 GUID 及 move、同 tag 递归、不同 tag 整体 replace。Sequence move 索引及操作字段待细化，禁止模糊语义。

### CV18–20 边界及实现
Prefab Override 由 Gneiss 维护作者意图，即使与基础值相等仍保留；Core Patch/Diff 不负责继承、Rebase、多文档事务、Undo 历史。Serialization 可直接 Plan→Writer 或 Capture→Value→Codec，两条路径须同语义，具体 R07；Set 默认 Map Key+Null、Optional 透明/null（拒绝内部可编码 null 的默认契约）、引用 GUID、Variant/Owned Object Tagged 属 Serialization 策略。Scalar inline、GUID inline 候选，String/Record/Sequence/Map/Tagged 共享，Binary 使用 shared_byte_buffer。packed sequence、hash cache、HAMT、自定义引用计数延期；不冻结 sizeof(value)。目录 core/value/，无独立 Data DLL，无 property_id.h。

### 验收
VT01–20：13 kinds、共享/移动、builder 不可变、scratch 不逃逸、重复名称、map key/排序、sequence 身份/排序/空模式、tag、数值范围精度、NaN/零、严格 path、patch 失败原子、inverse、diff 往返、未知名称不 intern、并发读取、跨 DLL、深度/节点/资源限制。Benchmark 大 Record/长 Sequence/连续编辑/Undo 内存/批次 Patch/直接编码对比 DOM。未测试。

---

## 来源与实施说明

- `caors-core-v0.03.md`：Core 所有权、Callable、Signal、Buffer
- `caors-value-v0.01.md`：Immutable Core Value / Patch / Diff

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。


## v0.11 执行约束
work_item 与 job_function 使用 move-only noexcept callable；失败提交不消费。跨线程 callable、buffer 与 resource 保活，不能用 scratch 保存跨挂起状态。
