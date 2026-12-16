<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 公共命名与身份

目标拼写按 CAORS-000/008 逐项核对，不推断已有接口。GC-A04 的通用部分如下。

1. Namespace 表达领域，不表达物理层级。
2. 类型名不机械重复领域名称。
3. 保留区分职责、身份及生命周期的必要限定词。
4. 跨领域组合代码优先保留 namespace 限定。
5. 后缀职责：manager 管理状态及生命周期；service 长期领域能力；registry 注册事实；catalog 可查询定义；context 操作依赖与权限；provider 提供能力；loader 加载构建；resolver 解析；builder 构建；executor 执行；scheduler 编排；ref 非拥有或逻辑引用；handle 受管理对象句柄；id 身份；record 数据记录；description 描述数据；instance 实例；state 可变状态；snapshot 时点状态；view 表达观察或访问方式，不统一所有权。具体所有权与有效期由领域契约决定。
6. 建立 Canonical Symbol Inventory，不机械全局重命名。

| Canonical symbol | Owner | naming_status | Contract / Source |
|---|---|---|---|
| caors::value | Caors | accepted | CNP / [Naming](namespace-policy.md) |
| caors::value_builder | Caors | accepted | CNP / [Naming](namespace-policy.md) |
| caors::value_path | Caors | accepted | CNP / [Naming](namespace-policy.md) |
| caors::value_patch | Caors | accepted | CNP / [Naming](namespace-policy.md) |
| caors::value_step | Caors | accepted | CNP / [Naming](namespace-policy.md) |
| caors::value_tag | Caors | accepted | CNP / [Naming](namespace-policy.md) |
| caors::stable_type_id | Caors | accepted | [Identity 与 Meta 重构规格](meta-identity-refactor.md) |

## Meta 读写访问命名

- 对象或参数的 const 限定能自然决定读写权限时，使用同名重载，例如 `any::data()` 和容器 Traits 的 `element()`。
- 同一宿主需要独立请求只读与可写访问时，成对入口采用 `xxx_const` 和 `xxx`。前者只读，后者请求可写访问，例如 `try_borrow_const()` 和 `try_borrow()`。只读句柄本身的 const 限定不决定目标是否可写。
- 操作表的两个函数指针也按此规则命名，例如 `element_const` 和 `element`。回调类型在对应操作名后加 `_fn`。成对权限字段使用相同方向，例如 `borrow_const` 和 `borrow`。只读操作始终调用只读入口，可写入口缺失时不得提升权限。
- 名称描述类型、参数传递方式或显式授权时保留必要限定，例如 `const_any_ref`、`parameter_mode::mutable_reference` 和 `allow_mutable_borrow`。

## B02 公共术语与后缀（Accepted）

| 契约 | 默认语义 |
|---|---|
| B02-D01.1–3 | id 为非拥有身份；ref 默认非拥有且不保证目标存活；handle 为领域间接访问，保活、失效、访问由领域契约规定。 |
| B02-D02.1–3 | view 表达观察或访问方式，不统一所有权；snapshot 固定逻辑版本，不自动冻结外部资源内容。 |
| B02-D03.1–2 | owner 管理生命周期；lease 持有有限使用资格或需求；scope 限定操作、访问或任务范围；token 表达身份、资格、取消或完成凭证。拥有型主类型不强制 _owner。 |
| B02-D04.1–2 | service 提供领域能力；manager 管理对象状态与生命周期；registry 注册索引；catalog 描述目录；context 提供特定执行环境而非 Service Locator；runtime 持续执行环境；scheduler 调度；executor 执行；provider 提供数据或能力；backend 实现技术契约；adapter 转换接口。不为命名增加抽象。 |
| B02-D05.1–2 | desc 创建或配置描述；config 持续策略；options 单次可选行为；params 调用参数；request 操作请求；result 操作结果；record 领域记录；entry 管理条目；state 当前状态；data 无更明确名称时使用；info 描述或查询信息；event 已发生事件；command 请求执行命令；packet 跨执行域数据单元。减少冗余限定词。 |
| B02-D06 | 领域权威契约优先于通用命名默认规则；不机械替换，不改变所有权、持久身份或 ABI。 |

## B04-D01–06 身份术语（Accepted）
Identity 表达身份，不拥有目标或授予权限；Generation 区分代次并防止槽位复用导致旧身份复活；Incarnation 表达一次具体存在，可用代次、GUID 或其他机制实现；Revision 表达同一逻辑对象的状态版本，Undo 恢复内容不复活旧并发控制 Revision；普通运行状态不自动增加 Description Revision。Epoch 隔离有效时期，Sequence 在明确作用域内排序；不建立全局 Epoch。Version 必须明确具体语义。持久 GUID 与运行时身份独立，Undo 恢复作者 GUID 不复活运行时 Incarnation。不统一位宽、编码或提前建立 Strong ID Framework。有限代次不得静默回绕导致旧身份复活。

## B05-D01–09 Error / Result / Diagnostic（Accepted）
D04–09：显式领域错误优先、受控异常、Result/try_ 不蕴含 noexcept；Admission/Outcome/Business Result 分离；外部输入须运行时验证；部分成功显式允许、不新增三态 Result；诊断输出不改变结果；长期错误拥有化或保活，Wire Error 独立编码。权威见 CCE、CAE、CDL、IO、RPC。
权威见 [Caors Core Error Lifetime](core-error-lifetime.md) CCE17–27、45–49；各领域错误独立，Category 不机械对应 Target，不新增全局枚举；保留轻量 Error、有界拥有型 Report，报告失败不覆盖原错误，不新增重复框架。按语义转换，必要原因有界保留，Native Error 在适配边界转换；操作失败与已有资源可用性独立。具体领域 errc 拼写、注册及转换签名未冻结。
