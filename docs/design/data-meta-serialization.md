<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Caors Data / Meta / Serialization — v0.264
已确认 CDI37–76。CAI14–19 是上游审计/研究主题编号；本设计将其中已确认的语义收敛为 CDI 契约，不代表实现完成、源码已存在或所有 CAI 研究均成为 Release Gate。

- CDI37: 保留 Identified Sequence 基础设计；按 Schema 编辑需求选用，不强制所有数组；普通删除重建不复活身份，Undo 可恢复作者身份。
- CDI38: 元素身份与位置分离
- CDI39: 增加稳定 Sequence Anchor
- CDI40: 明确 Begin/End/Before/After
- CDI41: 保留位置序列下标
- CDI42: 首版 Anchor 解析为具体 Patch
- CDI43: 插入位置与移动最终下标分离
- CDI44: 缺失 Anchor 明确错误
- CDI45: Gneiss 管理 Anchor Conflict
- CDI46: Data Path 与 Meta Path 独立
- CDI47: 共享同语义 Step
- CDI48: Editor 保存逻辑 Property Address
- CDI49: Native Path 按当前注册代解析
- CDI50: Value Ref 不持久化
- CDI51: 结构化 Step 编码
- CDI52: 字符串路径用于显示调试
- CDI53: 普通 Property 不强制 GUID
- CDI54: 显式 Schema Migration 改名；删除、拆分、未知映射明确报告，不以空根替代失败路径。Patch Batch 不自动承诺强保证；需要强保证时使用候选及合法提交。
- CDI55: Canonical 基于逻辑相等
- CDI56: 优先复用现有编码
- CDI57: Canonical Profile 版本化；Authoring、Runtime、Wire、Canonical 编码用途分离。Schema Fingerprint 使用版本化逻辑 Profile，覆盖持久字段、类型、必需性、集合身份、解释相关默认值、引用及约束；排除纯 UI、Native 地址及 ABI。具体数值、UTF-8、键排序及算法先审计再冻结。
- CDI58: 不静默合并逻辑类型
- CDI59: 规范编码与领域 Build Key 分离
- CDI60: 研究增量编码及 Hash Sink
- CDI61: 结构工作量不等于 CPU 时间
- CDI62: 字节、分配、输出限制分离；限制输入、深度、节点、集合、字符串、输出及工作量；允许直接 Reader/Writer 或领域 Codec，不强制 Value 中间树。
- CDI63: Immutable Data 不替代 ECS
- CDI64: 优化基于 Benchmark
- CDI65: 保留单 GUID Capability
- CDI66: 复合地址使用 Record/Codec
- CDI67: 不强制新增 Structured Reference Capability
- CDI68: Unsupported Scan 不等于无引用
- CDI69: 保留声明式和自定义迁移；首版支持明确的相邻版本升级及线性组合，缺步失败，不要求降级或复杂路径搜索。稳定类型身份与显式 Schema Version 分离，自动 Fingerprint 基于规范化逻辑 Schema，不依赖 C++ ABI；同版本不同 Fingerprint 报诊断。新增带默认值字段可补充，重命名须显式映射，类型转换须明确规则，未知数据不得静默丢弃。迁移在候选 Value 上执行，失败不改变输入。通用 Data/Path Migration 不依赖 Gneiss 领域。
- CDI70: Data/Path Migration 分离
- CDI71: 复用 Path Migration Status
- CDI72: 声明式与回调寿命分离
- CDI73: 回调保活代码及捕获
- CDI74: 不强制所有 Migration 持有 DLL Token
- CDI75: 显式相邻 Schema Chain
- CDI76: Gneiss 管理完整 Prefab Override Migration

## 实施与验收
Anchor 解析以当前序列为准；移动先排除源，拒绝自引用及缺失锚点；不静默回退。持久路径保留 Step 类型、严格键和逻辑字段名。Canonical 先审计 Value 相等及 Writer，再建立跨平台 golden vectors；区分结构、字节、分配和输出预算。复合地址保留 instance_path/object_id，扫描不支持须报告。迁移回调及析构保活模块；测试相邻版本、路径删除、无法解析、并发及卸载。CAI14-A/B、15-A/B、16-A/B/C、17-A/B、18-A/B、19-A/B 保留。

## v0.122 Namespace 协调
CNP01–36 已确认，Data 默认扁平（CNP20 修订）；目标命名以 [namespace-policy.md](namespace-policy.md) 为准，历史 API 示例不代表最终命名。具体 Data 符号及 CAORS-008 已确认。

## v0.124 Meta API correction
Canonical target: caors::meta::any_ref / const_any_ref replace retired Caors instance. Owning any is move-only; value_ref::read returns owning any, try_borrow/try_borrow_const return borrowed references. Host and registry generation must outlive borrows. Readable、Writable、只读 Borrowable、Mutable Borrowable 独立；Getter 返回值不伪造借用。未受保护的 Value Ref 不跨异步访问范围；重新解析逻辑地址。Native Any 与 Logical Value 分离；实际 allocator、擦除析构及模块代码须保活，不强制 Any 持有整代。Historical instance examples are not target API. See migration design for GCM79–100.

## CAI14–19 与实施任务映射

CAI14–19 是上游审计主题，不是独立实施任务；其已确认设计语义以 CDI37–76 为准。当前任务入口：CAI14 → CDI37–45 / CAORS-121–124；CAI15 → CDI46–53 / CAORS-125–127；CAI16 → CDI55–59 / CAORS-120、128–130；CAI17 → CDI60–64 / CAORS-128、131–133（131、133 为 Research，不自动成为 Release Gate）；CAI18 → CDI65–68 / CAORS-134–135（不强制新增 Structured Reference Capability）；CAI19 → CDI69–75 / CAORS-134、136–138。CDI76 的完整 Prefab Override Migration 归 Gneiss，Caors 只提供通用 Data/Path Migration。任务范围及依赖以 Caors Implementation Plan 为准。

## v0.140 — Stable Type Identity（GC-A02，Accepted）
类型归属和注册接口按[Identity 与 Meta 重构规格](meta-identity-refactor.md)迁移。以下 v0.140 签名保留为原始候选，当前可用名称见 [Meta 参考](../reference/meta.md)。

历史审计结论：当时固定源码未定义 `caors::meta::stable_type_id`；这是新增设计需求，不是现有 API 证据。当前目标及实施入口见下方稳定类型身份契约与 CAORS-134。
- 独立强类型，底层 `caors::guid`；不是 alias。持久类型身份跨会话、进程及 Registry Generation，类型重命名不改变已声明身份。不得由地址、Registry index 或不稳定 native type hash 派生。
- 与 GUID 显式转换，支持比较、Hash、序列化；轻量值类型，不持有 Registry、Generation、Native Pointer，不分配内存。不提供普通随机生成入口；身份由显式声明/注册契约确定。
- 普通持久实例身份仍使用 guid，不新增通用 stable_id；不为此提前建立 Strong ID 框架。字段名表达职责而非重复底层表示。
- 反射、组件、资产类型 Catalog、序列化、Schema 与 RPC 类型身份边界统一使用该语义；不替代 native type identity、反射 type 对象或运行时 handle。非持久 Native Type 不强制 Stable Type ID；逻辑类型演进通常保留 ID。Registry-local handle、Schema Version、Fingerprint 独立，多 Registry 不混用绑定。Editor 显示元数据与持久逻辑 Schema Fingerprint 分离；历史 Schema 不要求历史 Native Type。GC-A07 已确认 Wire DTO 可复用该轻量值类型，不引入 Reflection Runtime；具体编码待核验。
候选 API（具体空值、构造、访问器、Hash/Codec 签名及 ABI 待实施审计）：
```cpp
namespace caors::meta {
class stable_type_id {
public:
    constexpr stable_type_id() noexcept = default;
    explicit constexpr stable_type_id(guid value) noexcept;
    constexpr guid value() const noexcept;
    constexpr auto operator<=>(const stable_type_id&) const noexcept = default;
private:
    guid value_;
};
}
```
验收：普通 GUID 不隐式进入类型身份 API；跨注册代/进程序列化 round-trip；重命名保留声明身份；重复注册身份按现有契约拒绝；核验 Hash/比较一致性、无额外分配及消费者编译。Caors 原地演进，先审计现有类型 GUID API 与兼容影响，不自动套用 Gneiss breaking-change 政策。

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
