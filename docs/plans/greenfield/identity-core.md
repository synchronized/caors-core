---
document_id: caors.greenfield.identity-core-design
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Identity / Core 详细设计

上位：[架构](architecture.md)、[契约](contracts.md)。以下为新增候选决策，不是已实现接口。

本设计中的候选接口按[本版延期项](../greenfield-architecture.md#候选能力的延期条件)确定 v0.10 验收范围。

## Identity

| 组件 | 公共入口 | 直接依赖 |
|---|---|---|
| guid | guid、parse、format | Base；随机生成实现 Platform |
| declared | type_guid_traits、type_name_traits | guid、Base |
| runtime | type_id、string_name | declared、Memory、Containers、Base |

GUID 固定 16 字节，规范文本为小写 8-4-4-4-12，按文本顺序存字节，不使用 Windows GUID 内存布局。解析接受大小写但拒绝非法长度；nil 是合法值但不可注册为持久类型。v4 使用系统熵并设置版本及 variant 位；失败返回专业错误。v5 如提供按 RFC 字节序和 SHA-1 规则，非安全用途。声明 traits 无默认持久 GUID，不从编译器名称生成。

ID-DETAIL-01：type_id 为域内非零编号，0 无效；remove_cvref 保留指针和 pointee const，void 无效。普通原生类型采用模块注册域内 token，禁止仅凭名称合并。跨 DLL 共享类型采用显式共享类型登记：宿主声明共同身份、ABI 前提和提供方，运行时分配同一编号；GUID 不证明原生类型相等。每个模块须在首次查询某个共享类型的编号前完成该类型的共享登记。若该模块已为它发出私有编号，补登记返回冲突，既有编号保持有效。该限制按类型生效，运行中加载的插件仍可登记其他尚未查询的类型。未登记的类型只保证模块域内一致。局部 token 的地址复用通过模块世代隔离，卸载前注销且编号不复用。模板入口与显式登记如何绑定须原型验证；不能承诺任意 T 自动跨 DLL 相等。编号耗尽显式失败，便利入口若无错误返回则 fail-fast，不能返回伪造 ID。

模块域在开放查询前接入同一 Runtime 的基础标量表。清单包含 `bool`、`int`、`unsigned int`、`float`、`double`，以及 `<cstdint>` 的 8、16、32、64 位有符号与无符号精确宽度整数（如 `std::int8_t`、`std::uint64_t`）。宿主和插件使用相容 ABI，清单按该 ABI 的实际 C++ 类型去重。同一类型的不同别名共用编号；有符号与无符号类型、独立的字符类型和枚举即使大小相同，也分别保留其身份。清单外的类型仍遵循模块私有或显式共享规则。编号的有效范围仍为当前 Runtime 寿命。

规范标量各自声明一个面向反射的名称和一个固定的非 nil GUID。布尔值用 `bool`，固定宽度整数用 `i8/u8`、`i16/u16`、`i32/u32`、`i64/u64`，浮点用 `f32/f64`。同一实际类型的所有别名读取同一声明。例如，在 `int` 与 `std::int32_t` 同型的 ABI 上，二者均显示为 `i32`。独立类型即便具有相同大小，也不会继承另一类型的名称或 GUID。GUID 在首次分配后冻结，后续修改显示名仍保留原值。跨版本识别使用 GUID，运行时比较保留域内编号。具体值见[标量身份表](https://github.com/synchronized/caors-core/blob/2d31bf79/include/caors/core/detail/scalar_identity.h)。

ID-DETAIL-02：string_name 以 UTF-8 字节序列精确比较，不自动大小写折叠或 Unicode 归一化；空名称保留明确编号。表按哈希分桶后比较完整字节，碰撞不合并。字符串地址稳定至 Runtime 结束；读写同步，失败不发布半条记录；限制数量和字节预算，外部输入走 try 接口。持久化使用文本。禁止以驻留表作为任意用户数据缓存。

## Core

ownership 依赖 Memory、Base，其中仅 owned_object 为保存实际类型编号使用 Identity。functional 按需使用 ownership，buffer 使用 Containers、Memory、Base。Core 各组件均与 Meta 注册表独立。

| 类型 | 所有权与失败契约 |
|---|---|
| owned_object | 独占完整对象；保存实际 type_id、原始地址、视图地址、析构函数、资源、size/alignment；构造失败释放裸块；移动仅转移描述，不移动对象 |
| erased_storage | move-only 值存储；ops 表含销毁及可选移动构造；不持有反射身份；SBO 仅用于满足对齐、大小、noexcept move 的类型，其余堆存储 |
| unique_ptr | 不新增重复公共类型；普通所有权使用 STL，运行期擦除 deleter 由 owned_object 解决；若需要 typed view 则提供显式借用 |
| function_ref | 非拥有调用视图，不接收可能悬空的临时对象；空调用为前置条件违反 |
| delegate | 非拥有对象+函数绑定，显式寿命；不承诺任意闭包拥有 |
| unique_function | move-only 拥有闭包，支持 move-only 捕获；SBO 复用擦除存储；空调用明确错误/契约违反 |
| byte_buffer | 独占可变字节，长度与容量分离；增长检查溢出，失败保留原内容 |
| shared_byte_buffer | 不可变共享字节，原子引用计数；冻结须复制或证明无外部可写别名，不能仅移动原 buffer 就宣称安全 |

所有 ops/deleter 必须不抛析构异常，提供代码活过最后调用。release 返回完整所有权描述；基类视图不替代完整对象地址。资源借用长于存储，跨资源转移不得错误释放。SBO 移动改变地址；不提供稳定地址承诺。共享 buffer 资源须活过最后引用。普通非共享对象外部同步。

## 验收证据
V-I01 同名局部类型、cv/ref、指针、跨 DLL 显式登记、卸载重载；V-I02 GUID golden vectors、随机失败；V-I03 驻留并发、碰撞、预算耗尽。V-K01 多重继承视图析构、构造失败、过对齐；V-K02 SBO/堆移动、move-only callable、空调用；V-K03 buffer 冻结别名与跨资源释放。V-I01 的原型结果见 [P03 记录](../../records/2026-12-06-greenfield-p03.md)；V-I02 和 V-I03 的原型范围见 [P19 记录](../../records/2026-12-07-greenfield-p19.md)。共享额度契约见[已确认决策](../greenfield-architecture.md#基础模块已确认契约)。V-K01 至 V-K03 的当前覆盖与所有权依赖边界见 [P14 记录](../../records/2026-12-07-greenfield-p14.md)。


### Capability 身份（ADR-002）
跨 DLL capability<T>() 依赖共享 Runtime 的 type_id 一致性；P03 验证共同能力类型查询、未登记局部类型隔离及卸载重载。不得另建 GUID 身份系统绕过 Identity。
