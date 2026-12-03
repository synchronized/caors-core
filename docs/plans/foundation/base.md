---
document_id: caors.foundation.consolidated.caors-base-design
version: "0.12"
design_status: accepted_target
implementation_status: not_started
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-11-30
source_documents: 4
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Caors Base Design — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：Base、原生身份、内存资源和容器的目标设计。注意原 Memory 文档中的 Arena/Pool 属 Core 范围，此处保留原完整约束并标注实现模块所属。

## 阅读导航

1. [Base 基础类型及工具](#专题-01base-基础类型及工具) — `caors-base-v0.01.md`
2. [Native Identity 与 StringName](#专题-02native-identity-与-stringname) — `caors-native-identity-v0.01.md`
3. [Memory / PMR / Arena / Tracking](#专题-03memory--pmr--arena--tracking) — `caors-memory-v0.01.md`
4. [Container 与 Allocator](#专题-04container-与-allocator) — `caors-container-v0.01.md`

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。


---

## 专题 01：Base 基础类型及工具

*来源：`caors-base-v0.01.md`，保留原始决策编号与验收条件。*

## Base 重构设计

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

B01–16、CB01–06、CB24。Base 负责配置、基础内存/容器、错误、身份、Hash、时间；不依赖 Core Logging。保留 .h、snake_case、现有导出宏；不包装所有 STL。

### Result / Error
替换现有同时持有 E/T 的 result 为 expected 互斥存储；`result<T,E=error>`、`unexpected(e)`、void、move-only、非默认构造 T；不支持引用 T。value() 检查，* / -> 要求成功；不吞原生异常。C++20 tl::expected 候选，具体选型及 ABI 待验证。基础 error 少量通用错误，模块独立错误类型；保留 std::error_code 适配，不维护覆盖 Gneiss 的全局 error_domain。复杂诊断独立。分配失败 bad_alloc；正常失败 Result；内部不变量 Fatal/Assert。

### 基础工具
ASSERT Debug 检查、Release 不求值；VERIFY 始终求值检查并报告；FATAL 最小输出后 terminate。GUID 保留 16 字节、nil、标准文本 parse/format，增加 v4 平台随机、v5 SHA-1、consteval literal、字节序排序、无分配格式化。稳定类型身份直接使用 guid，由声明或注册显式指定。XXH3 快速 hash 候选，SHA-256 内容完整性，SHA-1 仅 UUIDv5；不持久化 std::hash。chrono steady/system，模拟时间归 Gneiss。移除 locator，不提供通用 object 基类。身份见 native-identity；内存/容器见对应计划。

### 验收
Result 分支/异常/不可复制及非默认构造；GUID 标准向量、格式、排序；ASSERT/VERIFY 求值；跨 DLL 导出；Web 编译。

---

## 专题 02：Native Identity 与 StringName

*来源：`caors-native-identity-v0.01.md`，保留原始决策编号与验收条件。*

## 原生身份与驻留名称

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

CB07–24；用户选择 C：共享类型身份与局部操作分离。

`type_name<T>()` 仅诊断；`type_id_of<T>()` 仅 shared_native_type，未声明类型编译拒绝；顶层 cv/ref 移除，保留指针目标 const。uint64、0 无效、递增不回收；同 Runtime 跨 Registry/DLL 一致，不持久化。显式 traits::type_identity<T> 共享 key、可选稳定 GUID；内置类型和常用模板由库提供，组合 key 编码待原型。Lambda/Callable/Promise 无需全局 ID，Ops 只用于操作。Capability ID 独立强类型域。首次登记可能 bad_alloc，不声明 noexcept；冲突明确失败。检测 key/GUID/size/alignment/ABI 不一致，但无法证明 ODR。RTTI 非强制，可用于诊断。共享声明算法、冲突报告及模板覆盖为 P0 验证，不宣称已实现。

StringName：显式 intern(text)、find(text)、view；空名称无 entry，find(空) 返回空名称候选。不可变稳定 entry，永久池，无 reset/引用计数；mutex 查找/登记，已有 entry 无锁读取。索引 string_view 借用唯一拥有文本，避免临时分配。相等指针，**缓存内容 hash**（CM25 覆盖早期指针 hash），透明 hash/equal 支持 string_view 查询，排序字节字典序；不自动驻留不可信输入。池内存纳入 Tag 统计。进程寿命，统一 Runtime 实现。持久化文本而非指针。

测试：跨 DLL 同类型、不同共享类型、匿名/局部拒绝、模板规范化、冲突、并发首次登记、OOM、透明查询不分配/不驻留、退出顺序。

---

## 专题 03：Memory / PMR / Arena / Tracking

*来源：`caors-memory-v0.01.md`，保留原始决策编号与验收条件。*

## Memory 重构设计 CM01–CM27

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

### 协议
Base 普通堆 `allocate(bytes, alignment, tag)` / `deallocate(ptr)`；固定 system backend，mimalloc 可选构建配置，不运行时切换、不接管全局 new。支持跨线程、过度对齐、溢出检查、bad_alloc、nullptr 释放。类型化 create/destroy 正确清理构造异常。PMR 使用 `std::pmr::memory_resource`，不维护自定义虚协议；PMR 释放匹配 size/alignment/equivalent resource，禁止混用普通堆与 PMR。try_allocate 仅专用设施可选。Header 布局、后端元数据与 Tracking 分离，待实测。

### Resource / Tag
固定 Tag0 default_resource，不跟随 std 默认，不提供 setter。Tag uint32、开放名称登记、进程级稳定，不依赖 StringName/TypeID；resource(tag) 返回稳定 PMR。Tagged resources 同堆且原始分配记录可恢复 tag 时互相等价；跨 tag 转移 buffer 仍记原 tag。Arena/Pool 按实例身份。内部 Tag/Tracking 索引走不递归 raw backend；StringName/TypeID 可走长期 tagged resource。Resource 非拥有，必须活过所有依赖者；DLL 代码同样存活。

### Arena / Pool
Core linear_block 借用 span，固定容量 try_allocate，mark/rewind/reset。arena_resource 不可复制移动，支持借用初始 buffer、上游增长块、稳定地址、marker owner/generation/LIFO，reset/rewind 默认保留块，release 归还拥有块；外部块不释放。回收不析构对象，先销毁所有依赖对象；活动 marker 时禁止 reset/release。arena_scope 不可移动，RAII rewind。复用 CAORS stack_resource 的 marker 机制，合并 monotonic；改变旧 reset 语义。thread_scratch 统一 TLS，禁止跨 await 或跨线程。多尺寸 pool 标准 PMR，fixed_pool 按需，暂缓自研 size_class_pool；不引入对象管理器。

### Tracking / Budget
Off/Basic/Full 候选，公开布局不变；Basic count/live/peak/tag，Full 活动记录/guard/fill。避免递归与重复统计：上游 reserved 和 Arena used 分开；GPU/第三方/OS mapping 独立。Tag 不绑定硬预算，Core resource_budget 提供非阻塞 reservation，领域决定淘汰。默认 tracking 等级待实测。

### 迁移
resource→PMR，删除双向 adapter 与可换 default；保留内部域、tracking、裸 memory_block；stack/monotonic→arena；size_class_pool 延后；allocator 规则见 container。旧接口在调用者迁移后删除。验收 MT01–20 见 validation。

---

## 专题 04：Container 与 Allocator

*来源：`caors-container-v0.01.md`，保留原始决策编号与验收条件。*

## Container 与 Allocator 重构设计

目标设计，不代表 v0.8.0 已实现；API 片段为设计示意。

### Allocator
非拥有 PMR 指针，默认固定 CAORS resource。copy/move/swap propagation 均 false，is_always_equal false。普通复制构造选择默认 resource，普通移动构造继承源，显式 allocator 构造使用指定 resource，赋值保留目标；swap 要求资源等价（否则标准前置条件违反）。不等价移动赋值可能逐元素移动并抛异常。uses_allocator / uninitialized_construct_using_allocator 传播至参与协议的嵌套元素及 pair；不自动迁移任意业务对象内部借用。保留现有 construct 机制并验证。

### 容器
标准 vector/string/deque/list/map/set/unordered_map/set + CAORS allocator；允许显式 allocator 模板参数。small_vector 优先复用并适配新契约；flat hash 候选按真实负载比较，不能假定 iterator/reference 稳定。string 是 UTF-8 约定的字节容器，不保证每次修改合法；string_view 借用。StringName 透明查询需要一致的内容 hash 与 equal（见 native-identity）。byte_buffer/shared_byte_buffer 归 Core；identified_sequence 随 Value 讨论；slot_map 按需；ECS sparse set 优先 EnTT。

验收：传播、嵌套 pair/string、跨资源移动、异常安全、对齐、small_vector、透明查找、WASM；不强制替换 STL。

---

## 来源与实施说明

- `caors-base-v0.01.md`：Base 基础类型及工具
- `caors-native-identity-v0.01.md`：Native Identity 与 StringName
- `caors-memory-v0.01.md`：Memory / PMR / Arena / Tracking
- `caors-container-v0.01.md`：Container 与 Allocator

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。


## v0.11 执行约束
跨线程资源须支持实际并发分配/释放；资源寿命覆盖 frame/state/队列，scratch 不跨挂起。详见 [caors-execution-async-jobs-design](execution-async-jobs.md)。
