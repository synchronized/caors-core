---
document_id: caors.foundation.consolidated.caors-serialization-design
version: "0.12"
design_status: accepted_target
implementation_status: not_started
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-12-02
source_documents: 3
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Caors Serialization Design — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：R07A–F 完整目标设计：授权、Plan、执行、构造、Codec、Reader/Writer、Format、Schema、Migration。

## 阅读导航

1. [授权、策略与 Plan Set](#专题-01授权策略与-plan-set) — `caors-serialization-plan-v0.02.md`
2. [Capture / Construct / Restore Into / Replace](#专题-02capture--construct--restore-into--replace) — `caors-serialization-execution-v0.01.md`
3. [Constructor / Factory / Custom Codec](#专题-03constructor--factory--custom-codec) — `caors-serialization-codec-v0.01.md`

4. [Plan 内部实现细化](#专题-04plan-内部实现细化sp0120现行)
5. [Reader / Writer / Format](#专题-05r07d-reader--writer--format已确认)
6. [Data Schema](#专题-06r07e-data-schemase0117已确认)
7. [Schema Migration](#专题-07r07f-schema-migrationsf0118已确认)

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。

## 后续章节状态

R07A–F 保留原设计和验收编号。现有接口、格式 v1 和本机验收范围见本页末尾的[M05 落地约定](#m05-落地约定)。


---

## 专题 01：授权、策略与 Plan Set

*来源：`caors-serialization-plan-v0.02.md`，保留原始决策编号与验收条件。*

## Serialization — R07A 授权、策略与 Plan Set

已确认目标设计；未实施。来源：Gneiss serialization-refactoring-design-v0.06.md 现行 R05–R09，以及 CAORS v0.8.0 type_schema.h、schema_query.h、schema_registration.h、operations.h。历史附录不作为契约。

| ID | 契约 |
|---|---|
| SA01 | Native、Reflectable、Serializable、Editable 独立。 |
| SA02–03 | Serialization 自有类型安全 record/field Metadata，经 Proxy DSL 注册；Meta 不依赖 Serialization，不设 serialization section。 |
| SA04–05 | Record 默认 explicit_only；all 显式选择；field inherit/include/exclude；选中不支持字段报错，不跳过。 |
| SA06 | required 表示存在性，不是非 Null；缺失非必需字段保留构造初值或现有值。 |
| SA07 | 稳定逻辑名称唯一字段身份；无 property_id/field_id；重命名迁移数据及持久化路径；格式局部索引非身份。 |
| SA08–09 | 14 种策略及逻辑表达见下表。 |
| SA10–11 | 显式策略优先，其次是本注册代专门登记的 Codec，最后推导唯一默认表示。详见[现行策略选择](#现行策略选择)。 |
| SA12 | `T*`、`std::unique_ptr<T>`、`std::shared_ptr<T>`、借用视图、runtime handle、type_id、Meta Handle、resource、callable 不默认持久化。选中属性后仍须有类型自己的持久化策略，反射解引用不参与默认策略选择。 |
| SA13–14 | 独立 immutable plan_set 强持 registry_ref；plan 借用 set；无反向所有权，无第二 Registry。 |
| SA15–16 | plan_set_builder 显式 root、仅收集 root Metadata 的 declared roots，eager reachable；未登记 root 需 typed/type 入口；不在执行期编译。 |
| SA17 | 递归占位与非拥有节点链接；结构递归合法，纯 representation 循环拒绝。 |
| SA18–19 | Capture、Construct、Restore Into、Replace 分别验证；root 可声明所需操作集合，具体默认值待定。 |
| SA20 | 节点缓存选定 Property/Binding/子 Plan/构造操作；封闭策略集合，Codec 扩展。 |
| SA21 | Registry 上下文严格匹配，不隐式 rebind。 |
| SA22 | Nullability 三态 never_null/may_be_null/unknown；透明 Optional 内部必须 never_null。 |
| SA23 | Key 转换保持原生等价关系；Core Key bool/i64/u64/string/guid；Set value 必须 Null；确定性按逻辑 Key 排序。 |
| SA24 | Plan 格式无关；直接 Reader/Writer 不强制 DOM。 |
| SA25 | 宿主完整构建 Registry + Plan Set 后发布环境；失败保留旧环境。 |

### 现行策略选择

2026-12-02 修订 SA10–11、SC17–18。Codec 使用 Serialization 自有的 `serialization::cap::codec` 协议，通过类型构建器的 `capability()` 登记。此决定取代早期的 Codec metadata 方案。

1. `serialization::use_capability<C>{}` 为类型选择现有协议。`record` 选择字段记录；`variant_schema` 为 Variant 选择并配置稳定标签。相同 Variant 选择可与其标签配置共存。指向不同策略的显式声明冲突，指定协议或必需配置缺失时构建失败。
2. 没有显式策略时，当前注册代为该类型登记的 Codec 优先。兼容读写器的旧静态 Codec 不参与推导。
3. 其余类型必须有唯一默认表示。关联映射和顺序序列同时可用时，诊断列出两者。`sequence_identity` 与 `sequence` 合成带身份序列，仅用 `use_capability<sequence>` 选择。`representation` 须显式选择，链上的每个转换类型独立授权。
4. 每个原生类型的 Plan 节点只保存所选策略。采集、构造、就地恢复和整值替换各自校验所需操作，缺少操作或子计划不可用时构建失败。构造函数或工厂绑定沿用 Record 规则。

### 策略表
| 策略 | 表达 | 约束 |
|---|---|---|
| Scalar | canonical kind | 合法操作；借用输入文本的类型须通过业务 Codec 保存快照 |
| GUID | GUID | 精确类型 |
| Enumeration | String | 首登记 canonical 名，别名读入，未知值拒绝 |
| Record | Record | 稳定 Type GUID、显式 policy、稳定名称 |
| Sequence | Sequence | owning、complete、合法元素、固定长度校验；借用 span 的快照由业务 Codec 提供 |
| Identified Sequence | identified Sequence | 非 nil 唯一 GUID、身份感知插入 |
| Map | Map | owning、complete、无歧义 Key |
| Set | Map<Key, Null> | 同 Map Key 约束 |
| Optional | Null 或内部值 | 内部 never_null |
| Variant | scoped Tagged | schema GUID + stable alternative ID；非 index，valueless 拒绝 |
| Owned Object | Null 或 global Tagged | 实际 Type GUID、显式候选 |
| Identity Reference | GUID | nil 空，不递归目标、不加载 |
| Representation | 表达类型的 Value | 显式选择 |
| Custom Codec | 自定义 | 由本代登记，可显式选择 |

### API 候选
```cpp
builder.type<player>(player_guid)
    .metadata(serialization::record{})
    .property<&player::health>("health")(serialization::field{})
    .commit();
// record_policy: explicit_only/all; field_policy: inherit/include/exclude
// field 默认 include，required 默认 false
serialization::plan_set_builder plans{registry};
plans.add_declared_roots();
plans.add_root<player>();
auto compiled = plans.build();
```
实际调用检查所有 Result。plan_set_ref 为共享不可变 Owner；内部节点非拥有链接。Plan Node 含 native type、strategy、operation qualification、ops、不可变策略数据。Record field 含 name、property、child plan、required；Variant alternative 含 stable ID、native index、child plan。Plan 不含格式物理 offset。多个 Plan Set 可选不同 roots/操作要求，不任意覆盖持久化语义。

### 验收
SAT01–20：授权独立、两种 record policy、include/exclude、required/null、非法字段、稳定名称、策略歧义、禁止回退、borrowed/partial、未登记 root、结构递归、representation 循环、独立操作资格、Optional nullability、Key 等价、Registry 保活、跨上下文拒绝、并发只读、失败不发布、格式无关。全部未运行。

### 待定
Root 默认操作集合、Codec/Factory、执行签名、格式及 Schema 迁移、限制与 StringName intern 授权。Gneiss 原文仍保留。无源码修改。

### Root 与查询补充（现行，覆盖旧收集规则）
SA26：Serializable 与 Root 独立；`serialization::root{required_operations}` 为类型安全 Metadata。`add_declared_roots()` 仅收集该标记；`add_root<T>()` / `add_root(meta::type)` 显式添加。重复 root 合并操作要求；动态组件/资产由 Gneiss 添加，CAORS 不感知领域。默认一个主要 Plan Set 为 Gneiss 集成建议。
SA27：plan 为借用 set/node 双指针候选，set 非复制非移动，节点地址稳定；find<T>/find(type_id)/find(type_guid)/find(meta::type) 查询所有可达节点，缺失返回无效，不隐式编译；GUID 索引仅非 nil 合法 GUID；type 查询严格上下文匹配。子节点不保证独立 Construct。
SA28：节点缓存选定 facade、字段、子节点、构造计划、nullability、操作资格；首版封闭 variant，strategy ops 为后续优化候选，不冻结 ABI。公共执行入口仅接受 plan（SD54–55 覆盖旧 set 便利入口）；缓存 plan 须保活 set，generation 切换重新查询。Replace 资格还依赖实际目标安装能力。

---

## 专题 02：Capture / Construct / Restore Into / Replace

*来源：`caors-serialization-execution-v0.01.md`，保留原始决策编号与验收条件。*

## R07B — Capture / Construct / Restore Into / Replace

目标设计，未实施；API 为候选。依据已确认会话及 Gneiss serialization-refactoring-design-v0.06.md 现行章节。

| ID | 契约 |
|---|---|
| SB01–02 | capture(plan,const_any_ref)→value；construct(plan,value)→any；restore_into(plan,any_ref,value)→void；replace(plan,const value_ref&,value)→void，均 Result。Replace 不等于重启根生命周期。 |
| SB03–04 | Capture 优先 const borrow，仅能力缺失才 read 拥有候选；失败不回退；完整 Record 包含全部选定字段，不省略默认值，不发布部分结果。 |
| SB05–06 | 默认 Construct 为 value construct + restore，失败析构候选；Restore Into 保持根地址、类型、生命周期，子借用不保证，禁止 placement 重建根。 |
| SB07–08 | Required 缺失失败；非必需缺失保留现有值或新对象初值。Record 先预检 kind/GUID/字段/结构，再执行；不模拟任意 Setter。 |
| SB09–10 | 直接借用递归恢复；叶节点正式 set；完整替换可 construct+set；Setter 部分 Record 需 read candidate + restore + set 保留缺失值；无合法路径拒绝。 |
| SB11–12 | Replace 先完整构造再安装，失败不安装；强保证取决于实际安装及前置条件，allocator 不等价不得 swap；不新增多套 replace API。 |
| SB13–14 | Sequence 完整集合，固定长度精确；保留目标 resource；identified GUID 非 nil 唯一、顺序精确保留，不保证原生元素地址或业务状态；不自动 rebase。 |
| SB15 | Map/Set 完整集合非 upsert；Key 转换及原生等价冲突验证，Set value 必须 Null。 |
| SB16–17 | Optional Null reset，非 Null construct/emplace 或原地恢复；透明内部 never_null；Variant 按 schema GUID+stable ID 映射 index，未知拒绝，valueless 不当 Null。 |
| SB18 | Owned Object 默认候选 Owner 直接构造实际 Derived，恢复验证后移动 Owner；不经 Any release/adopt；即使同动态类型也默认替换内部对象。 |
| SB19–20 | Representation construct B→from_representation→Any A→安装，整体边界；Identity Reference 仅 GUID，不加载、不解析、不保活；保留领域扫描语义。 |
| SB21–22 | execution_options 显式 scratch/result resource、limits；内部 execution_state 不为服务定位器；长期结果不依赖 scratch，内部 allocator 显式传播。 |
| SB23–24 | StringName 默认 existing_only，显式 allow_intern；未知字段默认 reject，可 ignore；Core Value/Editor 保留未知数据，无 native sidecar。 |
| SB25 | 不提供通用 native apply_patch；Core Value Patch 后由领域同步或恢复。 |
| SB26–27 | 拥有型错误路径、类型、消息；depth/nodes/container/string/binary/total 限制，数值待定。 |
| SB28 | 不自动业务 finalization；外部副作用不回滚。 |

### 路径及异常
沿用 Gneiss R08-07：Native value_path 与 Core Path 独立；identified index 转 GUID，Optional 透明，Variant index 转稳定 tag，Owner actual GUID；Representation/Scalar/Enum/Reference/Custom 默认整体边界，动态无身份 Sequence 默认整体；Setter 可能提升写回边界。直接恢复可能部分修改，候选失败析构；成功安装清空 Any，预检查失败保持，原生失败可能改变候选。标准容器保留目标 allocator；不保证任意业务对象深层 resource。

### 验收
SBT01–28：不可复制捕获、按值 Getter、失败无部分结果、候选析构、根地址、Required、缺失保留、Setter 写回、只写安装、Replace、allocator、固定长度、身份、Key 冲突、Set、Optional、Variant、不可移动 Derived、Owner 失败、Representation、引用不加载、scratch、intern、unknown、限制、异常、诊断生命周期、无激活。未运行。

---

## 专题 03：Constructor / Factory / Custom Codec

*来源：`caors-serialization-codec-v0.01.md`，保留原始决策编号与验收条件。*

## R07C — Constructor / Factory / Custom Codec

目标设计，未实施；API 为候选。依据已确认会话及 Gneiss serialization-refactoring-design-v0.06.md 现行章节。

| ID | 契约 |
|---|---|
| SC01–03 | 表达策略与构造策略分离；construction_kind unavailable/native_default/bound_constructor/bound_factory/strategy_defined；默认 Native Value Construct 无需注册 constructor<>。 |
| SC04–06 | Constructor Proxy Metadata constructor_binding{字段名...}，按参数顺序绑定当前 Record 直接字段；Plan 缓存局部 field index、child plan、parameter mode、具体 constructor、remaining fields。 |
| SC07–09 | 消费字段不重复写回；绑定字段 Construct 必需；无默认参数/自动匹配；T/const T&/T&& 合法，T&/const T&& 首版拒绝；临时参数不得逃逸。 |
| SC10–11 | Factory Proxy factory_binding 同字段绑定；支持 T 返回及可合法安装 result<T,E>；后者不自动支持不可移动 T。 |
| SC12–13 | construction_slot<T> 受控最终存储 emplace/generate，单次构造，失败由 Owner 析构已构造候选，无 release/adopt/逃逸；先内部原型，公共扩展签名待定。 |
| SC14–16 | Representation 原生到原生；Codec 原生到逻辑数据，格式无关；选择统一 logical_reader/writer，Core Value adapter，可选 DOM bridge，不维护两套独立语义。 |
| SC17–18 | Codec write/construct/restore_into 独立可选，Replace 组合；通过类型化绑定登记 serialization::cap::codec；按 SA10–11 选择。 |
| SC19–21 | Codec 提前声明子 Plan 依赖、动态候选或宿主 root；Schema 显式或 opaque；引用语义声明无引用/子 Plan/专用扫描，不猜 GUID。 |
| SC22 | 唯一显式构造绑定优先，冲突失败；否则策略明确默认路径；不按输入重载匹配，不失败回退；capture-only 无需构造。 |

### API 候选
```cpp
builder.type<texture_desc>(texture_guid)
    .metadata(serialization::record{record_policy::all})
    .property<&texture_desc::width>("width")
    .property<&texture_desc::height>("height")
    .constructor<uint32_t,uint32_t>()(
        serialization::constructor_binding{"width", "height"})
    .commit();
```
参数原生类型须精确匹配，所有参数候选构造完成并固定地址后创建 Argument。构造后仅恢复未消费字段。Construction Slot 与 Owned Object 的共同机制待验证；普通容器不新增任意原地构造协议。

### 验收
SCT01–18：默认构造、非默认 Record、字段绑定、消费字段、缺失、冲突、move-only 参数、immovable、Factory 失败、slot 析构、无回退、Codec 资格、依赖、格式一致、Schema、引用、Owner 最终存储、临时借用。未运行。

---

## 来源与实施说明

- `caors-serialization-plan-v0.02.md`：授权、策略与 Plan Set
- `caors-serialization-execution-v0.01.md`：Capture / Construct / Restore Into / Replace
- `caors-serialization-codec-v0.01.md`：Constructor / Factory / Custom Codec

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。


## 专题 04：Plan 内部实现细化（SP01–20，现行）

Plan 是单类型执行入口，Plan Set 拥有共享、可递归的有向图，不是每次调用生成的树。普通子类型直接链接，动态 owned object 从预编译候选表按实际 native ID / GUID 选择，未列入候选即失败。公共 plan 不暴露子节点内部布局；Schema 导出通过内部遍历。

SP01–09：14 种策略封闭，Custom Codec 为开放扩展点；`strategy_data` 为 `std::variant<std::monostate, ...>`，唯一策略类别来源，kind() 显式映射，不持久化 variant.index()。Plan Node 由 `hash_map<type_id, unique_ptr<plan_node>>` 稳定拥有，field_plan 连续存储。先注册占位，再递归填充；freeze 拒绝 monostate、valueless、无效链接及非法循环。Ops+erased data/多态节点仅优化候选。

SP10–20：Expression 与 Construction 语义独立，公共 construction_kind（unavailable/native_default/bound_constructor/bound_factory/strategy_defined），复杂绑定数据归具体 strategy。Record 绑定参数按参数顺序缓存最终字段索引及 parameter_mode，不重复缓存 field.child；预计算剩余字段。Freeze 验证 kind 与局部数据一致。默认构造复用 restore，绑定构造只恢复未消费字段；四项操作资格独立，禁止 restore 销毁重建根对象。

```cpp
struct field_plan {
    string_name name;
    meta::property property;
    const plan_node* child;
    bool required;
};
struct constructor_argument_plan { uint32_t field_index; parameter_mode mode; };
struct constructor_binding_plan {
    meta::constructor constructor;
    vector<constructor_argument_plan> arguments;
    vector<uint32_t> remaining_fields;
};
struct plan_node {
    meta::type native_type;
    operation_flags operations;
    nullability nullable;
    construction_kind construction;
    strategy_data strategy;
};
```
Factory binding 同理，保留 R07C 的参数与安装约束。递归执行调用内部 write_impl/restore_impl 等，共享 state，不递归调用公共 capture。字段优先 const borrow，仅能力缺失时 read 拥有型 Any，失败不回退，临时值保活到子调用完成。

## 专题 05：R07D Reader / Writer / Format（已确认）

### 统一执行协议（SD01–28、SD54–55）

沿用 reader/writer 名称，逻辑协议覆盖 Core Value 13 kinds。单一执行语义，Value adapter 非强制 DOM；Codec 使用同一协议。旧 context、默认全局环境、运行时策略开关及 set 执行便利入口取消（覆盖 SA28）；plan_set 只拥有和查询。execution_options 包含 scratch/result resource、depth/nodes/container/string/binary/total 限制、unknown reject/ignore、StringName existing_only/allow_intern。内部 execution_state 单次调用，持有借用 plan/options、有效资源、路径、计数、临时对象；codec_context 受限于声明子 Plan、共享预算与诊断，不是服务定位器。

```cpp
result<value, diagnostic> capture(plan, meta::const_any_ref, const execution_options& = {});
result<void, diagnostic> write(plan, meta::const_any_ref, writer&, const execution_options& = {});
result<meta::any, diagnostic> construct(plan, reader_node, const execution_options& = {});
result<void, diagnostic> restore_into(plan, meta::any_ref, reader_node, const execution_options& = {});
result<void, diagnostic> replace(plan, const meta::value_ref&, reader_node, const execution_options& = {});
```
Value 便利重载通过 value_reader 转发；typed overload 仅类型擦除包装，已擦除对象严格检查 Registry。无隐式编译或 rebind。

### Reader / Writer（SD29–38、SD53）

Reader root() 返回非拥有 reader_node（reader 指针+后端 handle 候选）；valid/kind、read_bool/i64/u64/f32/f64/guid/string/binary；as_record/as_sequence/as_map/as_tagged 返回 Result 强类型 View。Record type/size/at/find(name)，Sequence mode/size/at/identity_at，Map size/at/find(key)，Tagged tag/content。支持重复读取、乱序字段、父节点不受子遍历影响；缺失与 null 区分。Reader 默认拥有解析存储，显式借用优化；销毁后所有 view/node/借用失效，原生结果不得逃逸借用。后端可用 DOM、偏移索引或局部缓冲，不强制完整 DOM。

Writer streaming event：write_null/bool/i64/u64/f32/f64/guid/string/binary；begin_record(optional GUID,count)/field(name)/end_record；begin_sequence(mode,count)/element_identity(guid)/end_sequence；begin_map(count)/key(value_key)/end_map；begin_tagged(tag)/end_tagged。每次调用 Result；字符串/binary 仅调用期借用。单根、准确数量、字段/键后恰好一个值、tag 恰好一个子节点、identified 每元素非 nil 唯一身份，拒绝重复字段/键。公共状态栈复用验证。失败 session 不保证字节回滚；value_writer 完整成功才 finish 交付。输出 buffer/string/同步 byte_sink/Value Builder，不依赖 IO/VFS/Async。

### Format（SD39–52）

Value、JSON、MessagePack 首版；YAML/XML 延后。显式后端，无全局 format registry。schema_guided 与 self_describing 共享逻辑协议，前者依赖独立 Data Schema 而非 Meta；Reader 与 Writer 都需要对应 Schema。JSON 默认 guided、MessagePack 默认 self-describing 为候选。Format options 独立于 execution_options；format_limits 限制输入字节、深度、节点、容器、解码字符串/binary，检查长度溢出；执行另计原生构造与递归/Codec 预算。Format diagnostic 语法/偏移，execution diagnostic 路径/类型/操作失败，保留底层原因，错误拥有数据。UTF-8 合法，拒绝重复键、静默截断、隐式 string→number/number→bool、未知 tag 丢弃。普通输出与版本化 canonical encoding/hash 分离。

Schema-guided JSON：null/bool/number/string 原生表达；GUID UUID 字符串，binary Base64；Record object，已知 typed record 省略 GUID；positional sequence array；identified sequence 元素为 {"$id":uuid,"$value":payload}；string key map object，其他 key map 键值对数组；global tagged {"$type":guid,"$value":payload}，scoped tagged {"$case":id,"$value":payload}，domain 由 Schema 提供。业务字段不限名称，结构信封与业务 payload 分离，不转义、不猜测。Opaque 局部 self-describing。未知字段 reject 或 ignore（仍验证物理合法性/限制）；无源 Schema 不承诺无损保留未知逻辑类型。

Self-describing JSON：文档信封 `$format: caors.value`, `$version: 1`, `$value`；每节点 `$kind` 与独立 `$value`（null 无 payload）。kind 为 null/bool/i64/u64/f32/f64/guid/string/binary/record/sequence/map/tagged。i64/u64 十进制字符串；浮点往返精度，非有限值 nan/+inf/-inf，不保留 NaN payload；GUID UUID，binary Base64；record payload object，按需 `$type`；sequence `$mode` 即使空也保留，identified 元素独立身份信封；map 键值对数组；tagged global `$type` 或 scoped `$domain`+`$case` 互斥。业务 record 内字段不受保留名限制。

MessagePack guided 优先原生类型；self-describing 必须保留 signed/unsigned、f32/f64、record/map、sequence mode、GUID/tag 等区别；CAORS extension 表集中管理。v1 的 GUID 扩展号、节点布局与固定样本见[自描述 MessagePack 协议](../../reference/serialization.md#离线契约与格式往返)。Format Version 独立于 Schema/Library Version；guided 文档头由领域决定。普通 JSON 拒绝非有限浮点，以十进制整数文本保留 64 位精度；跨仅支持双精度的工具可使用自描述 JSON。

## 专题 06：R07E Data Schema（SE01–17，已确认）

Schema 描述逻辑数据而非原生执行；schema_set_ref 共享不可变 owner，schema 借用 set/node，稳定节点与连续子记录，支持共享和合法递归。无 Registry/Plan/函数指针/原生 Type ID/编辑器 widget/业务校验/asset resolver。字符串拥有，不强制 StringName 驻留。

Schema kind：13 Value kinds 加 optional、enumeration、opaque；不新增 Value kind。封闭 variant。Record optional type GUID、字段 name/child/required；Sequence mode/element/fixed_extent；Map key_kind/mapped；Optional element；Tagged cases(tag/content)；Enumeration canonical string 与允许别名；Opaque 无法静态展开，不意味着验证成功。映射：Scalar 对应逻辑标量；GUID/Identity Reference GUID（nil 空）；Record/Sequence/Identified/Map 直接；Set map→null；Optional transparent；Variant scoped tagged；Owned Object nullable global tagged；Representation 使用表达类型 Schema；Codec 显式 Schema 或 opaque。

export_schema(plan_set) 遍历已编译图；独立 schema_set_builder 支持历史/第三方/离线工具；最终相同不可变对象，不持有 native 环境。validate(schema, reader_node 或 value, validation_options) 检查 kind、required、unknown、type GUID、sequence mode/extent/identity、map key、tag、enum、limits；不执行原生代码；opaque 仅通用合法性，须标记不完整验证。结构成功不保证 constructor/setter 成功。Core Patch 独立，领域层组合 validate 后提交。

encode_schema(schema_set)→Value / decode_schema(Value)→schema_set_ref：节点表、文档局部索引、roots，先建节点再链接验证冻结；索引非稳定身份，不跨文档引用。具名类型 identity={type_guid,uint32_t version}，匿名无需版本；类型版本与 Gneiss 文档版本分离，源 Schema Set/版本清单提供依赖信息，不要求每个实例重复版本。契约文档 v1 与 opaque 验证状态已接入离线读取。

## 专题 07：R07F Schema Migration（SF01–18，已确认）

纯逻辑 Value→Value；旧 native 类型/Registry 不需要，但 custom callback 仍需要其实现代码存活。正常读写不强制 Value，迁移首版统一 Value。Format/Schema/Document/Library 四版本独立。schema version 单调 uint32，0 未版本化，正式从 1 起，已发布局部契约不可重定义；同 GUID 为同逻辑类型。每个 Schema Set 同 GUID 仅一版本，历史通过不同 set 保存；局部版本不代表完整传递依赖，必须明确 source/target 图与中间历史 Schema。

独立 immutable migration_registry + builder，显式注册 (GUID,from,to,rule)，无全局或 Meta 依赖。首版相邻版本前向线性链，每步唯一，缺少必要规则报错；不支持任意图/降级。保守自动迁移仅相同结构、新增非 required 字段保持缺失、兼容子结构递归；重命名/删除/新增 required/类型或 tag、mode、key、extent、enum 变化显式规则，不猜测业务语义。

Declarative Rule（可持久化）如 rename_field/insert_if_missing/remove_field，复用 Path/Patch；Custom Migration callback(Value,migration_context&)→Result<Value>，受限资源/Schema 查询/预算/诊断，不是服务定位器。显式规则负责当前节点完整边界，可显式请求子迁移；无规则才兼容递归，禁止重复迁移。每步及最终验证对应 Schema，有限 Value 树受预算约束。Migration Plan 可后续缓存 source/target 节点、字段对应、规则及子 plan，保活所有相关 Schema Set（含中间版本）和 Registry；首版直接执行即可。

```cpp
result<value, migration_diagnostic> migrate(schema source_schema, schema target_schema,
    const value& source, const migration_registry&, const migration_options& = {});
result<path_migration_result, migration_diagnostic> migrate_path(schema source_schema,
    schema target_schema, const value_path&, const migration_registry&);
```
options 含 scratch/result resource 与 limits。原始 Value 不变，失败不交付部分结果，不保证外部 callback 副作用回滚，不自动覆盖文件或版本清单。Path Mapping 状态 unchanged/remapped/removed/unresolved；简单 rename 可确定映射，Euler→quaternion 等复杂转换不猜测。Gneiss 负责 Override 意图、冲突、Rebase、多文档事务、文件提交和领域/类型迁移编排。

### M05 落地约定

游戏存档显式提供源、目标及中间快照。独立的 `record_migration` 持有本次使用的线性修订链；跨文档资产调度由宿主负责。离线契约按根导出，快照可独立保存和装载。Codec 可声明结构，未声明的载荷返回 `contains_opaque`。[契约与迁移接口](../../reference/serialization.md#离线契约与格式往返)

逻辑 reader 节点借用不可变值，逻辑 writer 接受完整事件流。常见普通配置保留直接编码路径；其他策略复用逻辑值和契约后端。上述设计示意中的可插拔 Reader handle、独立迁移注册服务和底层 ABI 均不作为已交付 API。具体运行证据见[M05 验收记录](../../records/2026-12-01-foundation-value-serialization.md)。
