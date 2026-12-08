---
document_id: caors.greenfield.meta-serialization-design
version: "0.07"
design_status: candidate
implementation_status: in_progress
validation_status: partially_validated
updated: 2026-12-07
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Meta / Serialization 详细设计

## Meta

依赖 Base、Memory、Containers、Identity、Core、Data。native ops → Identity/Core；descriptor → native ops；registry → descriptor；registration → registry builder；invocation → descriptor/any；cap → descriptor。Meta 从 Data 复用路径段、身份序列和数值转换规则。Data 保持独立，Meta 禁止依赖 Serialization。

native_type 描述大小、对齐、原生 ID、构造/析构/移动操作；不可用操作显式缺失。descriptor 记录声明 GUID、名称、属性、方法、基类及 capability。registry_builder 显式收集，freeze 校验重复 GUID/名称、基类环、引用存在性、签名及能力冲突；失败不发布新代。冻结代不可变，registry_ref 持有共享控制状态，描述符视图不得超越该凭证。发布由宿主同步交换；旧代继续有效直到最后凭证释放。模块代码由宿主按[卸载契约](contracts.md#宿主卸载插件)保活。

游戏侧的类型查询统一使用 `resolve`。验收时用同一个未登记类型核对原生视图回退和按 ID 或 GUID 查询未命中的结果；注册期保留严格检查登记结果的成员接口。[Meta 查询约定](../../reference/meta.md)

v0.10 的注册表按 CAORS 原生类型编号区分模块私有类型，移除 `find_type(const std::type_info&)` 和相应的 RTTI 辅助索引。已知具体类型时可按类型查询，持有 `type_id` 时可按编号查询。编辑器等需要派生属性的入口接收保留具体类型的借用视图，由掌握具体类型的一方创建，并保证对象在借用期间存活。通过 Meta 构造的对象可直接借用；从普通多态基类引用创建的视图保留基类类型。游戏类型可以沿用自己的继承结构。

any 拥有对象，复用 Core 擦除存储；any_ref/const_any_ref 非拥有，保存类型与地址，const 不可降级；基类转换使用注册调整函数，歧义拒绝。property 通过 getter/setter 或合法成员访问，不对任意 C++ 对象假定偏移；方法调用校验参数数量、类型、cv/ref 与返回寿命，默认不隐式数值转换；匹配或实例校验失败通过调用结果报告。启用异常时，已进入的原生方法抛出的异常原样传播给调用方。返回借用必须标注来源寿命。注册 DSL 在 meta::registration；traits 特化须一致可见。capability<T>() 以 type_id_of<T>() 查询当前 Runtime 内的能力，不要求 GUID 或版本；外部协议确需协商时由协议所有者定义，payload 类型及代码寿命明确；Meta 不认识 Codec。

验收 V-R01 重复、继承环、freeze 失败；V-R02 多继承地址调整、const、调用异常；V-R03 旧代并发读、Plan 持有、卸载屏障；V-R04 capability 类型查询、缺失、重复登记冲突及跨 DLL 一致性。

## Serialization

format 与 schema 独立依赖 Data 等低层；native 额外依赖 Meta，可依赖 format/schema。JSON/MessagePack/binary 各自命名空间；schema 与 native 独立消费。输入输出采用 span/byte_buffer 或明确流式回调，不负责文件 IO。

格式层定义 profile：JSON 普通模式只支持可无损表达的子集，bytes/guid/typed map/身份序列及需要保留数值种类的值使用显式带标签 profile；拒绝不支持类型而非静默丢失。标签编码必须有转义与版本，具体 wire grammar 待原型前冻结。MessagePack 同样明确扩展类型及版本，禁止未知扩展静默降级。Binary 初版仅候选，不承诺格式稳定。UTF-8 严格验证，重复键拒绝，尾部非空白拒绝，数值溢出拒绝。限制输入字节、深度、元素、分配及输出预算；失败返回偏移/路径，不发布部分 DOM。确定性输出按 Data 键序及固定数值规则，golden fixtures 验证。

v0.10 的 Schema 检查逻辑值的精确种类（含 f32/f64）、必需字段、容器结构及 Tagged 标签与载荷。验证保留输入原值，可离线进行。新对象由成员或构造函数提供初值，旧档补值由版本迁移处理，业务数值范围由游戏检查。[配置的业务约束](../../reference/serialization.md#配置的业务约束)

具名记录使用稳定 GUID 与版本。当前迁移按调用方指定的相邻快照向前执行，逐步验证，失败时原值可继续使用。按契约读取普通格式时默认拒绝未知字段，可显式跳过。可配置的特殊浮点策略、未知字段保留和迁移图自动选路已延期，恢复条件见[本版延期项](../greenfield-architecture.md#候选能力的延期条件)。

Native plan_set 绑定 registry_ref、schema 版本、codec 配置；冻结前验证字段映射、构造与写入能力、递归类型限制。codec 由 native 定义，借助 Meta 通用 capability 注册；不反向引入。恢复优先构造临时对象并验证，再以 noexcept commit 发布；无法事务提交的类型只提供明确 basic 保证的原地入口，不宣称强保证。直接编码路径必须与 DOM profile 一致。热重载宿主负责迁移与发布，旧 Plan 不跨代复用。

验收 V-S01 无 Meta 格式/Schema 消费；V-S02 golden、边界、恶意输入预算；V-S03 显式迁移链的断链及转换失败；V-S04 Plan 世代、Codec 版本、原生恢复事务；V-S05 直接/DOM 等价。V-S01 已在 Windows 共享与单线程 Web 静态安装包复验，见[离线存档格式与 Schema](../../records/2026-12-07-foundation-integration.md#离线存档格式与-schema)。原生存档可以独立消费，V-S05 的嵌套关卡配置已完成[两种格式的交叉读写复验](../../records/2026-12-07-foundation-integration.md#自定义玩家存档与关卡配置交叉读写)。V-S04 已复验两代业务 Codec 的选择，以及完整玩家候选被拒绝和就地部分写入的边界，见[读档失败记录](../../records/2026-12-07-foundation-integration.md#完整玩家存档替换与-codec-版本选择)。其余条目的整体验收仍在计划内。


### ADR-001 格式往返
普通无 Schema JSON 不保证浮点种类往返，不得宣称无损；Schema 引导 JSON 可恢复 f32/f64（检查范围及精度），带类型标签 JSON 无损 profile 必须保留种类与特殊浮点逻辑值。MessagePack 利用原生 float32/float64 编码，Tagged 使用明确扩展协议；候选 Binary 无损模式同样保留种类。普通 JSON 无法表示 NaN/Inf 时拒绝。Data 标签与格式类型标记分离，未知标记、冲突转义与 wire grammar 待验证。V-S06 对 V-D04/V-D05 做 capture/encode/decode/restore 与 Patch 后 Schema 验证；位级保真不在本轮保证内。
