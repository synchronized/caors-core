---
document_id: caors.foundation.consolidated.caors-meta-design
version: "0.12"
design_status: accepted_target
implementation_status: not_started
source_commit: ee680d5e4bd2468e67cc7f8834d066513f3e0032
updated: 2026-12-02
source_documents: 8
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->
# Caors Meta Design — 统一设计 v0.12

> 文档职责：附件 v0.12 的目标契约，尚未实施验证；不是当前 API Reference。
> 活动任务与实施状态以[开发计划](../foundation-redesign.md)为唯一入口，版本范围见[v0.9.0](../../versions/v0.9.0.md)。
> 保留的历史阶段、候选签名和“已确认”描述仅表示来源设计状态；实际验收另写 Record。


> **文档身份**：这是设计归并稿，不是已验证 API Reference；专题 accepted 只表示目标契约已讨论，未视为代码已实现。原文中的候选签名、未决问题及验收状态仍保留。
> **合并规则**：依据源文档的当前修订和覆盖条款；专门的 Review/“现行补充”优先于同一来源中的历史候选；未能在源码中验证的事项明确标识为待核对。
> **范围**：Native Descriptor、Registry、Any / Any Ref、Property / Locator、Method、Capability 和 Registration 的完整目标契约。

## 阅读导航

1. [Meta 总体模型](#专题-01meta-总体模型) — `caors-meta-design-v0.01.md`
2. [Native Descriptor / Registry](#专题-02native-descriptor--registry) — `caors-meta-registry-v0.02.md`
3. [Any / Any Ref](#专题-03any--any-ref) — `caors-meta-any-v0.01.md`
4. [Property / Value Ref / Locator](#专题-04property--value-ref--locator) — `caors-meta-value-ref-v0.02.md`
5. [Method / Argument / Constructor](#专题-05method--argument--constructor) — `caors-meta-method-v0.02.md`
6. [Capability Contract / Facade / View / Model](#专题-06capability-contract--facade--view--model) — `caors-meta-capability-v0.02.md`
7. [Registration / Metadata / Adapter](#专题-07registration--metadata--adapter) — `caors-meta-registration-v0.01.md`
8. [整体设计审查与当前修订](#专题-08整体设计审查与当前修订) — `caors-meta-review-v0.01.md`

## 文档优先级与语义

本归并稿按主题保留原始具体契约，避免丢失独立章节和测试编号。遇到原文的“覆盖”“现行补充”或“本轮新增”时按较新的明确修订解释；任何同级冲突记录为待确认，不能默默选择或为适配代码自行变更。仓库当前实现以源码与 Reference 为准；重构目标以本文件所合并契约为准。

## 优先修订索引

MRV01–12 的审查结论为现行补充，涉及延迟 descriptor thunk、子 Builder heap、Any SBO、Value Ref 移动降级、Setter 优先、Argument 借用与临时返回、Metadata 深不可变、Intrinsic 装配、多态 Owner 构造及代码寿命；具体文字保存在文末“整体设计审查与当前修订”及各专项自身的“现行补充”。开发前须同时遵循这些修订，不允许采用其覆盖的旧候选。


---

## 专题 01：Meta 总体模型

*来源：`caors-meta-design-v0.01.md`，保留原始决策编号与验收条件。*

## Meta 总体入口
R06A–F 目标设计已讨论确认；未实施，旧契约覆盖审计待完成。
Meta 提供 Native Descriptor、Frozen Registry、原生 Any/Ref、Property/Locator、Method/Argument、开放 Capability、类型安全 Metadata 和显式 Proxy 注册。无默认 Context、Layer、Instance、property_id、meta::value/variant、Objects 管理器。Any SBO + Heap，Owned Object 地址稳定；Registry 显式共享拥有，其他 Handle 借用。Serialization 独立授权，Core Value 独立数据模型。
### 专项阅读顺序
- [registry](meta.md)
- [any](meta.md)
- [value-ref](meta.md)
- [method](meta.md)
- [capability](meta.md)
- [registration](meta.md)
- [review](meta.md)

---

## 专题 02：Native Descriptor / Registry

*来源：`caors-meta-registry-v0.02.md`，保留原始决策编号与验收条件。*

## Meta Registry 重构设计（R06A / MR01–MR17）

目标设计，未实施。源码基准见元数据；已审查 registry.h、context.h、type.h，未全面审计实现。迁移来源为 Gneiss meta-refactoring-design-v0.07.md 现行 §1–9，非历史附录。以下 API 为示意。

### MR01–05 原生描述与类型视图
Native Descriptor 独立于 Registry，包含共享 type_id、size/alignment、可空 Core storage_ops、native_type_ops、intrinsic capabilities。关联描述使用延迟 thunk 避免递归初始化；不建立全局 descriptor registry。Type Record 独立拥有名称、可空稳定 guid、属性、方法、metadata、binding、基类和候选关系。同一原生类型可有不同 Registry 描述。原生类型须符合共享身份契约；remove_cvref_t，保留 pointee const，拒绝 volatile 借用。

```cpp
struct type_descriptor {
    type_id id;
    size_t size, alignment;
    const storage_ops* storage;
    native_type_ops native;
    span<const capability_entry> intrinsic_bindings;
};
class type {
    const registry* registry_ = nullptr;
    const type_descriptor* native_ = nullptr;
    const type_data* record_ = nullptr;
};
```
布局仅候选（64 位预计 24B）。resolve<T>() 无上下文；resolve<T>(r) 即使未登记也有 native fallback；resolve(r,id/guid/name) 仅查登记索引。无自动注册、Known/Registered 分类、type_kind 互斥分类。无记录仍可使用原生操作与 intrinsic capability。相等/hash 为 native ID + Registry 实例；same_native_type/is<T> 仅比较有效原生身份；两个无效 type 相等但非同一有效原生类型。descriptor 地址不作为身份。

### MR06–10 所有权、构建与发布
registry 不可复制移动、冻结后不可变；registry_ref 显式共享拥有（shared_ptr<const registry> 候选）。type/property/any/any_ref/value_ref/facade 不保活 Registry；Any 仅拥有对象，销毁依靠静态 Ops。原生代码、Registry、业务对象寿命独立。最后一个 registry_ref 可在任意线程释放，宿主负责线程亲和；扩展数据不得形成自持有循环，析构不依赖其他记录仍存活。

```cpp
class registry_builder {
public:
    template<class T> type_builder<T> type(guid id = {});
    template<class T> extension_builder<T> extend();
    result<registry_ref, build_diagnostic> freeze();
};
```
主 Builder move-only；子 Builder move-only，独立候选、weak_ptr 观察主状态；显式 commit，析构丢弃。正式结构声明唯一；扩展可先于声明并创建记录，可多次提交不同 metadata/capability 键；不修改正式结构，不覆盖已有键。允许前向引用。局部 commit 失败保留候选，不部分写入；成功消耗候选。Freeze 校验跨类型关系、GUID/名称冲突、基类存在性/循环/歧义、有效属性名冲突、Capability 上下文、Representation 循环、候选关系；不验证序列化资格。Prepare 完成分配与验证，失败保留 Build State；无异常 Commit 发布并消耗主状态，未提交子 Builder 不阻止 Freeze，之后提交失败。不可修复冲突重建。构建独占、禁止重入，发布由宿主同步。

### MR11–12 索引与 Generation
只保存显式登记/扩展及必要关系，不自动递归登记关联类型。native ID 索引拥有记录，GUID/名称索引借用；hash_map/unique_ptr 候选，types(r) 枚举全部记录。非 nil GUID 在单 Registry 唯一；名称透明查询不 intern 未知输入。冻结后并发只读，无每次查询锁。Generation 是宿主环境概念，不是 Registry 内部计数或 Layer；新旧 Registry 独立，旧 Owner 保活旧 Handle，新 Registry 与 Plan Set 均成功后宿主同步切换。失败保持旧环境；不自动迁移对象。ABI 不兼容定义不可借不同 Registry 共存。

### MR13–14 继承
显式 .base<Base>()，公开无歧义转换用 typed static_cast thunk，不用固定 offset。支持多继承及单路径虚基；拒绝多条反射路径（含虚菱形）、继承循环，不提供自动 downcast。Freeze 预解析转换路径。属性稳定逻辑名称在有效集合唯一，禁止覆盖，无 property_id/GUID；声明类型拥有记录，继承索引借用。Property 详细协议留 R06C。

### MR15–17 原生操作、上下文
Core storage_ops 含 size/alignment/destroy noexcept/可选 copy_construct/relocate_nothrow；Meta native_type_ops 含可选 value_construct/copy_assign/move_assign。原生异常传播；无异常析构不满足仍可描述借用但不可拥有。Capability 开放非互斥，细节 R06E。移除 context/default_context/get_registry/registry::instance、管理 Policy、Layer/Detach/Call Guard。原生精确 cast/assign 可跨 Registry，Property/Capability bind、Value Ref set、Plan 执行要求同上下文。resolve(r,type) 与 make_any_ref(r,ref) 显式重绑定；不直接重绑定 Any/Property/Value Ref/Capability View。DLL 保持加载到宿主退出，不承诺热卸载。

### 迁移与验收
REFACTOR registry/type_data/type_builder/base cast；ADD native descriptor/registry_builder/extension_builder；MOVE Type ID 至 Base；REMOVE 默认 Context、Layer、Snapshot 发布、管理 Policy、registered/type_kind。先迁移依赖再删除。MRT01–18：无上下文查询、fallback、多 Registry 身份及相等、先扩展后声明、前向引用、GUID 冲突、commit/freeze 失败原子性、并发只读、多基类调整、属性冲突、歧义拒绝、Generation 独立、未知名称不驻留、跨 DLL、不可移动类型、metadata 销毁。Benchmark 查询/Handle 复制/Property/Capability/构建成本。尚未编译验证。

### 未决
R06B–F 尚未归档；Any SBO 与稳定地址契约存在历史差异，待专项确认。Gneiss Meta 现行文档暂保留迁移依据，完整覆盖审计后再退出索引。


### R06 Review 现行补充（优先于前文示意）
MRV01/02：关联类型延迟 resolver；候选长期 heap 独立于 Build State；首版不使用私有 Arena。

---

## 专题 03：Any / Any Ref

*来源：`caors-meta-any-v0.01.md`，保留原始决策编号与验收条件。*

## R06B — Any / Ownership（MA01–17）

目标设计，API 为示意，未实施或验收。

### 公共契约
MA01–03：Any 纯拥有、move-only、空或拥有对象；显式 clone/copy_any，失败不清空原对象，原生异常传播。合并 owned_value，删除 released_owned_value/guard、任意 adopt/release。普通安装通过原生赋值/构造；稳定多态对象由 Owned Object 在最终存储直接构造。
MA04：`make_any<T>(args...)` 原位构造，`make_any(type)` 按传入的类型视图做原生值初始化。具名对象通过 `make_any_ref(type, object).to_any()` 复制到指定注册代。调用已登记的工厂或构造器须显式选择签名。[拥有原生对象](../../reference/meta-values.md#拥有原生对象)
MA05–08：basic_any_ref<access_mode> 分 read_only/read_write；as_const 单向降级；View 浅 const，Owner 深 const。make_any_ref(T&) 拒绝临时对象，Any borrow/borrow_const/try_cast 禁止右值及 const 右值。try_cast<T> 精确 native ID，拒绝引用/volatile，返回权限由 Access 和 T 的 const 共同决定。无自动基类/数值转换。显式 rebind 不借用 Wrapper 自身。
MA09：可写 Any Ref set(const_any_ref) 复制赋值，set(any&&) 移动安装成功清空，move_from(any_ref) 源仍活；原生赋值可跨 Registry。预检查失败不修改；原生异常不承诺回滚，候选仍活但可能已改变。别名检查待验证。
MA10–12：删除 instance；Property/Method 使用 Any Ref，逻辑位置用 Value Ref。用户明确选择 SBO+Heap（A），覆盖此前 heap-only 方向。
MA13–14：复用 erased_storage，32B 候选，尺寸/对齐合适且 nothrow move/destruct 才 inline；不可移动或可能抛移动使用 heap，拒绝抛析构。Any 移动、swap、reset、替换、析构统一使旧借用失效，不区分存储方式。原生赋值根地址仍有效，子对象按原生规则失效。clone 不影响源借用。析构依靠 Storage Ops，不查询 Registry；Registry/代码/Resource 生命周期由宿主保证。
MA15–16：generate_any<T>(factory) 直接 placement new T(factory())，支持保证复制消除；外部存储与内部 allocator 分离，显式 uses_allocator 构造入口候选，不用隐式全局上下文。
MA17：meta::value/variant 分别由 Method 协议/Core Value 替代。

### 验收
MAT01–08：SBO/heap、不可移动构造、不可复制 clone、借用失效、const 编译期隔离、临时拒绝、跨 Registry cast、跨 DLL 构造销毁。另测自别名、分配异常、Resource 寿命。未运行。

---

## 专题 04：Property / Value Ref / Locator

*来源：`caors-meta-value-ref-v0.02.md`，保留原始决策编号与验收条件。*

## R06C — Property / Value Ref（MV01–23）

目标设计，API 为示意，未实施或验收。

### 描述与位置
MV01–04：Property 是 Registry 类型描述，bind(host) 产生逻辑位置。稳定 string_name，无 property_id/GUID。成员、引用 Getter、按值 Getter、Setter、只写属性；读取拥有值需可复制或直接构造。正式 Setter 默认禁止可写借用；显式 allow_mutable_borrow 不得提升原生权限。Setter 优先，不绕过校验。
MV05–07：basic_value_ref<Access>，value_ref/const_value_ref；浅 const。valid 表示结构，available 表示当前位置，readable/writable/borrowable/const_borrowable 分离；查询不执行 Getter。read()->result<any> 始终拥有，引用复制或按值直接构造；try_borrow/try_borrow_const 返回真实对象借用，不保活宿主。
MV08–12：set(const_any_ref)/set(any&&)，精确类型与上下文，正式 Setter 优先，选择策略后不回退；成功消费 Any，预检查失败保持，原生失败可能改变候选。modify 优先真实可写借用，否则 read→同步 edit→set；仅能力缺失可选择候选，实际定位错误不得吞掉。modify_copy 强制候选写回（本轮新增，覆盖旧 Gneiss 禁止该 API）。直接编辑可能部分修改，候选回调失败不调用 Setter；Setter 拒绝应保持目标属性原值，不保证外部副作用回滚。
### Locator
MV13–16：开放类型擦除 Model，type/ops/erased_storage，readonly_ops、动态能力、borrow/read_construct/write_copy/write_move；无 Type ID 要求。拥有定位参数而非宿主；Move-only（覆盖旧 Gneiss 可复制契约），可按需求增加显式 clone。映射键 必须拥有，不能借用短命字符串。权限降级实现待验证。
MV17–18：Sequence 每次按 index 重定位，位置非身份；Identity 按 GUID 重定位；映射按原生等价关系，Optional/Variant 按当前状态；不缓存元素指针，不检测宿主悬空。
MV19–22：resolve_path 中间必须可按权限借用，叶允许 Getter；read_path 中间临时 Any 保活；modify_path 递归 modify，内层成功才外层写回；write_path（命名待统一）叶直接 set，支持只写属性。空路径根 Direct；禁止回调挂起和借用逃逸。Core Path 与 Native Path 分离，Optional/Variant/Owned Object 需显式原生步骤，不自动切换或创建。旧文档命名 meta::value_path/set_path 与本轮 property_path/write_path 有冲突，实施前统一，推荐沿用旧现行命名。
MV23：scalar_convert 显式检查范围/精度，构造目标 Any 后正式 set，不读旧值，不绕过 Setter。
Editor 长期保存领域身份+路径，不缓存 Value Ref。Core Patch 原子发布与原生修改非事务分离。
### 验收
MVT01–18：成员、值/引用 Getter、Setter 优先、显式借用、modify/modify_copy、失败不写回、不可赋值可编辑、sequence 重定位、identity 排序、映射键、Optional、Variant、嵌套写回、临时借用、自定义 Locator、scalar_convert。未运行。


### R06 Review 现行补充（优先于前文示意）
MRV04/05：as_const() && 移动降级，const& 禁止；先选择正式写入策略再检查可行性，执行失败不回退；modify_copy 为候选编辑。统一 meta::value_path / set_path。

---

## 专题 05：Method / Argument / Constructor

*来源：`caors-meta-method-v0.02.md`，保留原始决策编号与验收条件。*

## R06D — Method / Argument（MI01–21）

目标设计，API 为示意，未实施或验收。

### 参数与调用
MI01–05：argument 非拥有调用视图，不内嵌 Any；mutable_lvalue/const_lvalue/mutable_rvalue，首版无 const_rvalue。arg/carg/move_arg 借用真实对象（Any 重载借用内容），拒绝临时；move_arg 仅授予移动权限，不立即移动。按值左值复制、右值移动，T& 仅可写左值，const T& 三类，T&& 仅可写右值；检查实际构造能力。匹配/准备不消费原始参数，进入原生调用后可能改变，不保证回滚或参数构造顺序。重复使用右值视图不恢复原值。
MI06：内部 Call Frame 保活转换临时 Any，先完成存储再创建视图，避免 SBO 移动导致悬空。便利调用同步，引用结果不得逃逸临时参数。
MI07–10：Method Descriptor 保存 declaring type、参数 native/mode/name、返回 native/mode、ops/metadata；普通/const/static/free/noexcept/virtual 支持，& 限定候选，&&/volatile/variadic 暂缓或拒绝。DSL method<&fn>(name)，重载显式 static_cast。invoke 接受 any_ref/const_any_ref host 或无 host，span<const argument>；同 Registry、正确基类调整及 const 权限。
MI11–13：overload_set 精确匹配参数数量、native ID、权限、类别及构造能力；唯一匹配才调用。可写左值优先 T& 对 const T&、可写宿主优先非 const；不任意评分，歧义拒绝，注册顺序无关。默认/命名参数自动处理、自定义转换暂缓；无隐式数值/字符串转换，调用者显式准备。
### 返回与构造
MI14–16：invoke_result = result<variant<void_result,any,any_ref,const_any_ref>,invoke_error>，move-only。Void 与失败区分；不可移动值通过 generate_any 直接构造。引用返回借用宿主/外部长期参数/静态对象，注册者保证来源有效；禁止 T&& 返回和临时 Call Frame 引用逃逸；便利调用在执行前拒绝不安全引用返回，复制结果仅在引用仍有效时允许。
MI17–18：Constructor 共享参数匹配，返回 Any 并在最终存储构造；Factory 显式选择，失败不回退；Owned Object 直接构造另行协议。
MI19–21：移除 meta::value、invoke_value_result、instance；Lua 高频 typed thunk，通用路径使用 Method/Argument，转换由 Binding 负责。错误独立 invoke_error（invalid_method/host/context/const/count/type/category/constructible/ambiguous/unsupported_return/invalid_argument），原生异常传播，无事务。
### 迁移与验收
现有 argument.h/method.h/constructor.h/value/value.h 为审查基准；argument 重构、overload_set 保留、named_argument/转换选项暂缓、旧动态 Value 删除。MIT01–18：四参数模式、move-only、不可移动引用、const host、多继承、精确/歧义匹配、不消费、Void、不可移动返回、引用权限/寿命、Call Frame、Constructor、异常、跨 DLL、Registry、分配次数。未运行；需审查实际 thunk/匹配实现。


### R06 Review 现行补充（优先于前文示意）
MRV06：Argument 不保存 consumed；显式借用调用由注册者和调用者保证引用寿命；拥有临时参数的便利调用在执行前拒绝引用返回。

---

## 专题 06：Capability Contract / Facade / View / Model

*来源：`caors-meta-capability-v0.02.md`，保留原始决策编号与验收条件。*

## Meta Capability 重构设计（R06E）

目标契约，非现有实现。MC01–30 已讨论确认；签名及布局为候选。依据 Gneiss meta-refactoring v0.07 §10 现行契约、Capability V1 组织规则，以及 CAORS v0.8.0 的 static_capability.h、capability_facade.h、capability_bind.h 等公开头审查。

### 通用机制 MC01–09
- MC01/02：开放非互斥协议；不使用 type_kind 分类，不新增 object/record/choice/flags/serializable/installable/indirect 通用协议。Native Ops、Property、Metadata 独立。
- MC03/04：`binding<C>{C::ops_type ops, C::data_type data}`，空 Data 可用 no_unique_address；无 Data 的 Contract 统一通过默认空类型适配。Ops 类型擦除，Data 不可变、可拥有配置，不得有业务可变状态、缓存或 Registry 强引用环。
- MC05：Intrinsic 与 Registry 使用同一 Binding 布局；Registry 整体优先，无逐操作回退、合并或 configure_capability；重复 Contract 拒绝。
- MC06：规范适配头提供固定 intrinsic 候选集合，不能因 include 顺序或领域模块聚合改变 Native Descriptor；外部扩展优先显式 Registry 注册。关联 descriptor 延迟 thunk，避免递归初始化；模板递归另行限制。
- MC07/08：Facade 类型级，View 绑定真实 Any Ref，复用同一个 Binding，不重新查询；要求同 Registry 和匹配原生类型。浅 const，权限降级不重新选择 Binding；不绑定 Value Ref，候选写回由 modify 管理。均不保活 Registry/宿主。
- MC09：可选 Contract::validate(binding) 局部校验，validate_context(context,binding) 冻结校验；只读候选索引，不暴露未冻结公共 Handle，不保留 context，不自动安装依赖，不做持久化授权。未登记 intrinsic 上下文依赖在 bind/Plan 时验证。

### 内置协议 MC10–20
| Contract | 类型信息 | 对象操作 |
|---|---|---|
| scalar | canonical kind | read/write/construct（可选） |
| enumeration | underlying descriptor、entries | read/write/construct（可选） |
| sequence | element、fixed_extent、owns_elements、coverage | size/at/insert/erase/move |
| sequence_identity | 依赖 sequence | identity_at/find_index/insert(index,guid,any&&) |
| associative | key/mapped、ownership、coverage | size/contains/find/visit/insert/erase |
| set | key、ownership、coverage | size/contains/visit/insert/erase |
| optional | value_type | has_value/value/emplace/reset |
| variant | alternative_count/type | index/value/alternative/emplace |
| owned_object | base_type/candidates | has_value/dynamic_type/object/emplace/reset |
| representation | representation_type | to_representation/from_representation（Facade） |
| identity_reference | domain/target_type | read/write |

MC10 Scalar：六种 canonical bool/int64_t/uint64_t/float/double/string_view，typed ops variant；精确访问，显式数值转换，检查范围与精度，不隐式 bool/string 转换；string_view 借用默认不持久化，long double 不默认适配，GUID 不单设能力。保留可选直接 construct，非默认构造也可支持。

MC11 Enumeration：不默认 scalar；signed/unsigned 64 位 variant 数值，名称唯一，同值别名允许，首登记 canonical；未知值可读，scoped 写入检查底层范围，unscoped 默认仅声明值。intrinsic 可无 entries；注册整体绑定。Flags 为 Metadata 或显式扩展。

MC12/13 Sequence：同质有序，不保证 O(1)；vector/array/C array/deque/list/span/vector<bool> 等适配，string 默认 scalar，tuple 不默认 sequence。at 返回 Value Ref，按 host+binding+index 重新定位，proxy 不假造 bool&。fixed_extent 与 resizable 独立；resizable 表示插删成组支持，reorderable 表示重排支持，不承诺当前容量。move(from,to) 的 to 为最终索引，例如 [A,B,C,D] move(1,3) 得 [A,C,D,B]。原生操作约束不能仅靠 requires 声明判断。

MC14 Sequence Identity：非 nil、同序列唯一 GUID；优先 Core identified_sequence<T> 分离身份与值，允许显式嵌入身份适配但必须保护身份约束；无 sidecar/set_identity。插入原子维护身份和值，调用者提供新 ID 或恢复旧 ID；移动/重排/替换保持身份，按 GUID 重新定位。不得通过普通 Sequence 插入绕过身份约束，具体联动原型待定。

MC15 关联容器与集合：唯一可复制原生 Key，Key 只读，精确类型/上下文，无隐式转换。映射值的 find Locator 拥有 Key 副本，按原生等价关系重新定位，删除后不可用、等价 Key 重插后恢复。同步 visit 作用域借用，禁止同容器结构修改，无 unordered 稳定遍历保证。可提供跨步只读借用的绑定支持前向迭代器和范围 for，宿主须保持存活，结构修改后重新取得迭代器。无 multimap/multiset/rename_key/operator[]/upsert；重复插入/不存在删除报错。自定义 Key 持久化另行验证。

MC16 Optional：value() 可有效但 unavailable；set 不创建，emplace 重建，reset 销毁；旧借用不恢复。允许嵌套 Optional，持久化另有限制。

MC17 Variant：index() optional<size_t>，nullopt 为 valueless_by_exception，不等于 None；重复原生类型按 index 区分，持久化 Alternative ID 另定。value() 固定当前分支 Locator，切换不可用，切回恢复定位但旧借用不恢复。通用可切换适配要求所有分支可安装，否则只读。

MC18 Owned Object：独占 Owner，不适用于裸指针/shared_ptr；object() 返回 Any Ref，实际完整对象地址与实际 native ID 配对，不把 Base 子对象地址当 Derived。显式 polymorphic_as<Base>() 独立于 base<Base>()；动态候选 typed thunk 在候选 Owner 中直接默认构造 Derived，再移动 Owner，不移动原生对象；非默认构造走 Codec/领域 Factory。原生直接创建不受候选限制。无 release/adopt/clone；其他 Owner 专用创建协议待验证。

MC19 Representation：单步 T↔R，允许单向，不允许两方向均缺失；返回拥有 Any，成功构造、失败未构造；无 decode_into、View/Locator、自动转换图搜索。链允许，循环在 Freeze/Plan 各自范围拒绝；不保证无损。

MC20 Identity Reference：Domain 为共享 runtime type_id，Target 为声明目标 native descriptor，GUID read/write，nil 空，默认构造+write；无独立 construct、Domain GUID、resolve/load/保活/目标存在性验证，领域负责重映射；无复合身份。

#### MC15 关联容器能力命名

2026-12-02 的命名决定将 CAORS 唯一键到值的映射协议定名为 `meta::cap::associative`，适配有序和无序映射，与 `type_kind::associative` 一致。早期设计稿中的 `cap::map` 均指此协议，后续实现和验收以本节为准。仅存键的集合使用独立的 `cap::set`。Core Value 的逻辑种类与序列化格式仍称 Map。

#### 固定位置的 Tuple 协议

`meta::cap::tuple` 为 tuple-like 类型提供固定元数和逐位置的原生类型与借用。零元组是有效绑定；每个位置遵守宿主和元素的读写权限。已有 pair 适配通过同一协议提供第 0、1 项，旧 `pair_view`、`tuple_view` 转发到此协议。`std::array` 沿用 Sequence。Tuple 的存在本身不选择持久化策略。

### MC21–23 安装、持久化、扩展
所有普通安装用 any&&；成功清空，预检查失败保持，进入原生操作后失败/异常仍拥有但值可能改变。Set Key 复制，Owned Object 直接构造例外。无通用不可移动元素原地构造；已有值修改由 Value Ref 负责。只读 View 不开放修改。ownership 与 coverage 独立，标准拥有容器 complete，自定义默认 partial；complete 非持久化授权，Serialization 独立选择唯一合法策略。外部 Contract 可通过 Builder 注册，不依赖领域模块，不是 Service Locator。

### MC24–30 目录、命名及装配（覆盖上一轮目录/API 候选）
MC24 `caors::meta::cap`，内部 detail；MC25 按能力聚合，CAORS 使用 .h：
```
meta/cap/
  contract.h binding.h model.h access.h
  facade_base.h view_base.h
  sequence.h
  sequence/contract.h
  sequence/traits.h
  sequence/model.h
  scalar.h associative.h ...
```
其余能力按需拆分，不强制空文件。contract.h 定义 Contract/Ops/Data 和关联类型前置声明；sequence.h 定义 Facade/View；traits.h 强类型适配；model.h 擦除装配。普通使用者 include sequence.h；规范 descriptor 装配入口保证完整一致 Traits。通用发现实现位于 meta/detail。

MC26 命名：`sequence`、`sequence_ops`、`sequence_data`、`sequence_facade`、`sequence_view<Access>`、`sequence_traits<T>`；不使用 sequence_contract/sequence_capability/basic_sequence_view 作为第二套名称。通用协议使用 `cap::contract`、`cap::binding<C>`。协议描述使用 `cap::contract_traits<C>`、`cap::contract_info` 和 `cap::contract_info_of<C>()`，Proxy 协议构建器使用 `cap::proxy::builder`。Contract 以协议类型自身的 Base `type_id` 标识，`cap::contract_id<C>()` 返回 `type_id_of<C>()`。宿主类型与 Ops 类型分别按各自的类型取号。Contract 关联 ops_type/data_type/facade_type、可选 view_type<Access>/traits_type<T>。Contract 完整时 Facade/View 可仅前置声明；Concept 不要求其完整或可构造，避免循环。

MC27 `model<C,Traits>` 唯一模板扩展点，各 Contract 偏特化；Traits 默认 enabled=false，启用提供 value_type 和协议关联类型，强类型操作不接触 void*/Registry/Serialization；Model 检查实际可行性、生成 Ops/Binding，非业务入口。

MC28 非 CRTP `facade_base<C>`、`view_base<C,Access>`；Facade 保存 type+selected binding，View 保存 host+同一 binding；不公开任意 Ops 注入。View 提供 access/is_mutable、valid/get_type/data/as_const，浅 const，权限不可提升。纯类型级能力不实例化 View。具体访问权限 Ops 签名仍待编译原型，不能让只读 host 产生可写 Value Ref。

MC29 `type.capability<C>() -> C::facade_type`（缺失空 Facade），`facade.bind(host)` 与 `host.capability<C>() -> result<C::view_type<A>>`；绑定失败明确错误；无 View 的 Contract 不开放实例入口。MC30 外部 Contract 在领域命名空间如 gneiss::animation::cap，Model 偏特化在 caors::meta::cap，显式注册；不为已有 identity_reference 重复定义 Asset Reference。

### 迁移与验收
保留 Facade/Bind/Traits 思想；收敛 module_static_capability 聚合、raw ops 查询、动态注册至 Builder；删除 indirect、默认全局注册；pair/tuple 显式适配，factory/constructor 迁入构造体系。MCT01–25：多能力、intrinsic、整体覆盖、无逐操作回退、依赖、跨 Registry、const、Scalar、Enum、Sequence、proxy、move、identity、映射值重定位、Set 只读、Optional、Variant、Owned Object 不可移动、多继承地址、Representation 单向/循环、Identity Domain、自定义协议、消费异常、跨 DLL intrinsic 一致性。另测头文件独立编译、前置声明循环、无 View Contract、外部 Model、同 Ops 不同 Contract、Binding 保持及权限降级。未运行。

未决：精确 Ops ABI、空 Data 默认关联类型、身份感知插入联动、嵌入身份适配约束、静态发现跨 TU 原型、候选表及未登记实际类型解析。以上不是已实现能力。


### R06 Review 现行补充（优先于前文示意）
MRV01/07/09：关联 Descriptor 用延迟 resolver thunk（覆盖前文直接指针示意）；Binding 深层逻辑不可变；polymorphic_as<Base>() 生成 Base/Derived 创建 thunk，直接构造候选 Owner，成功移动 Owner，保留实际地址/调整地址/销毁/身份。

---

## 专题 07：Registration / Metadata / Adapter

*来源：`caors-meta-registration-v0.01.md`，保留原始决策编号与验收条件。*

## R06F Registration / Metadata / Adapter
目标契约，API 示意，未编译验证。
### MD01–05 构建
Registration 属于 Meta，保留 caors::registration；移除 meta/serialization section、默认 Context、Object 自动注册。registry_builder.type<T>(guid)/extend<T>() 创建 move-only 子 Builder，弱观察 Build State，独立候选；主移动不影响关联，销毁/替换/freeze 后旧提交拒绝。析构不提交；commit 局部原子，成功消费，失败保留。候选资源不得依赖主状态寿命，首版长期 CAORS heap。
### MD06–08 Proxy DSL（最终修订）
```cpp
builder.type<player>(player_guid)
    .name("game.player")
    .property<&player::health>("health")(
        editor_range{0, 100}, display_name{"Health"})
    .property<&player::speed>("speed")
    .method<&player::reset>("reset")(editor_action{})
    .constructor<>()
    .commit();
```
Property/Method/Constructor/Enum Value Proxy 统一 operator()(Entries...)，明确绑定候选局部索引（不是 property_id），通过通用 Proxy Base 转发链式接口；隐式转换不能替代成员转发。不引入 property_of/method_of 公共工厂，不采用 Last Property 状态。Proxy 短期借用，Builder 移动/销毁后不得使用，不独立提交、不保活、不自动提交。NTTP 成员/Getter/Setter/无捕获 Lambda，拒绝默认捕获状态。注册选项与 Metadata 编译期区分（allow_mutable_borrow、parameter_names 等）；选项适用目标须校验。
### MD09–13 Metadata
原生归一化 Type ID 键，单目标每类型唯一，重复拒绝，不覆盖。metadata_set 拥有 erased_storage，连续小集合线性查找候选；find<T>() 返回 const T*，不保活 Registry。不可复制/移动类型可直接构造（具体 emplace API 待原型）；析构无异常。深层逻辑不可变，不含可变缓存。Native Metadata 与 Data Schema 投影独立，后者不得包含原生地址或 runtime ID。
### MD14–17 扩展与能力
extend<T>() 可先于正式声明；添加类型/声明属性 Metadata、Capability，不改 GUID/name/结构/Getter/Setter，不覆盖、不对继承属性做 overlay。Freeze 解析目标。capability<C>()、capability<C,Traits>()、capability<C>(binding)；Registry 拥有 Binding，不公开裸指针注册。Enum 便利 Builder 共享 Type Builder 事务和 enumeration Binding，value(name, enum)(Entries...)。
### MD18–20 Adapter
Intrinsic 规范装配、Registry 显式适配（GLM）、领域 Adapter 分离；meta/cap/<name>/{contract,traits,model}.h，公共 cap/<name>.h；标准库和 CAORS 自有类型适配分别归入对应能力目录（例如 sequence/std.h、sequence/small_vector.h），同属 caors::meta::cap；math_meta.h 为候选。registration/{type_builder,extension_builder,enumeration,proxy,options}.h。禁止 Include 顺序改变 Descriptor，外部额外能力显式 Registry 安装；跨 TU/DLL 原型必做。
### MD21–24 模块与诊断
删除 batch_builder，显式 result<void> register_x(registry_builder&)；宿主失败丢弃候选，旧 Registry 不受影响。无静态自动注册，允许纯声明 Traits 宏。Fluent 首错误保留，后续不修改，commit 不部分提交；诊断含目标、名称、关系。静态/DLL 同一显式入口，模块代码保活，遵守 Runtime ABI。
### 验收
MDT01–20：主/子移动与失效、Proxy 链式及选项、NTTP、类型安全/重复/不可移动 Metadata、前向扩展、目标验证、三种 Binding、Enum 事务、首错误、原子提交、无全局、跨 TU/DLL、无 Serialization 反依赖、领域扩展及析构。均未运行。

---

## 专题 08：整体设计审查与当前修订

*来源：`caors-meta-review-v0.01.md`，保留原始决策编号与验收条件。*

## R06 Review — 整体契约
设计审查，非实现验收；旧 Gneiss Meta 逐条覆盖审计仍未完成。
- MRV01：关联 Descriptor 延迟 resolver thunk，避免递归静态初始化；模板递归另测。
- MRV02：子 Builder 候选独立长期 heap，不能依赖已销毁 Build State Arena。
- MRV03：Any SBO/Heap，销毁不查询 Registry，原生代码和 Resource 必须有效；不允许继续反射失效 Registry。
- MRV04：Move-only Value Ref 的 as_const() && 消耗 Locator；Any Ref/View 可复制降级。
- MRV05：先选 Setter/直接策略，再选 Copy/Move；any&& 缺 Move 可在执行前选 Copy，执行失败不回退。modify_copy 指候选编辑而非必然复制构造。
- MRV06：非拥有 Argument 无 consumed，移动权限不是一次性凭证；显式调用引用寿命由注册者/调用者保证；临时参数便利调用默认拒绝引用返回。
- MRV07：Metadata/Binding 深层逻辑不可变。
- MRV08：规范 Intrinsic 装配；int/vector/vector<bool>/optional/递归 node/外部类型和 Contract/跨 DLL 编译原型待验证。
- MRV09：polymorphic_as<Base>() 生成 Base/Derived 创建 thunk，在最终候选 Owner 直接构造，保存实际地址、调整地址、销毁和身份；成功移动 Owner，无裸 Release/Adopt。
- MRV10：Serialization 依赖 Meta 和 Core Value，Meta 不依赖 Serialization；持久化 Metadata 由上层定义。
- MRV11：ABI、模块代码寿命待测试。
- MRV12：旧契约覆盖未完成，Gneiss 原文仍保留。
### 实施顺序
M0 Base/Memory/Storage/Owned Object；M1 Descriptor；M2 Any；M3 Registry/Metadata；M4 Property/Locator；M5 Capability；M6 Method/Constructor；M7 DSL/Adapter；M8 迁移清理。每阶段独立编译测试。

---

## 来源与实施说明

- `caors-meta-design-v0.01.md`：Meta 总体模型
- `caors-meta-registry-v0.02.md`：Native Descriptor / Registry
- `caors-meta-any-v0.01.md`：Any / Any Ref
- `caors-meta-value-ref-v0.02.md`：Property / Value Ref / Locator
- `caors-meta-method-v0.02.md`：Method / Argument / Constructor
- `caors-meta-capability-v0.02.md`：Capability Contract / Facade / View / Model
- `caors-meta-registration-v0.01.md`：Registration / Metadata / Adapter
- `caors-meta-review-v0.01.md`：整体设计审查与当前修订

新文件不修改既有代码或历史文档。合并后的具体 API 仍以编译原型、源码审计与测试验证结果为准。


## v0.10 现行补充：Record 存储与冻结（已确认）

公开的 `meta::method` 表示一条具体声明，`meta::overload_set` 表示同名重载集合。两者分别借用 `meta::detail` 中的 `method_data` 和 `overload_set_data`。属性、类型和模块的内部存储分别命名为 `property_data`、`type_data` 和 `module_data`。注册阶段由 builder 持有候选 `type_data`，注册表在校验和索引插入成功后接管记录。

- `type_data` 首版由 Native ID 索引的 `unique_ptr` 独立拥有；GUID/name 索引借用。地址稳定为契约，容器不是 ABI。PMR 分配必须匹配删除器。
- `property_data`、`method_data`、`constructor_record`、`parameter_record`、`enum_value_record`、`base_record` 优先直接连续存储；capability/metadata record 同样优先连续，payload 独立管理。记录须可移动；不可移动 metadata payload 不要求整个 record 独立分配。
- Registration 阶段 proxy 使用候选局部索引，遵守既有 weak-state 与短生命周期约束，不使用长期 record 指针；禁止使有效索引失效的删除/重排。Freeze prepare 完成最终布局后才建立借用索引，commit 不抛异常；发布后禁止移动、增删。继承属性由声明类型拥有，派生 effective index 借用并保留必要 base cast path；property handle 是否需要 effective entry 或宿主类型仍待实现验证。
- 不提前抽象 stable_storage，不引入私有候选 arena；Arena 仅在 benchmark 后考虑，必须处理析构与失败清理。

```cpp
// 示意，非 ABI
struct type_data {
    vector<property_data> properties;
    vector<overload_set_data> methods;
    vector<constructor_record> constructors;
    vector<base_record> bases;
    metadata_storage metadata;
    property_index effective_properties;
    method_index effective_methods;
};
```
