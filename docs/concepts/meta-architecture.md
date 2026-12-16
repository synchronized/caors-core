<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Meta 的登记、冻结与借用

## 从登记到查询

1. `type_draft` 组织单个类型的声明，提交后记录交给 `type_store`。扩展通过 `type_editor` 写入允许修改的注解和能力。
2. 构建注册代时，`registry_state` 校验登记关系，`module_store` 整理模块全局函数的重载区间。冻结失败时撤销这次构建追加的扩展，调用者可以修正后重试。
3. `runtime_index` 为派生类型建立按名称查询的成员索引。可见成员的枚举顺序单独保存，引用排序完成的条目。无基类类型直接借用本地记录。
4. 查询继承属性或方法时，`get_declaring_type()` 返回声明者。访问派生实例时按基类路径调整地址。路径的 `offset` 是转换操作表下标，`depth` 是继承层数。

`registry_ref` 持有注册代。类型、成员和范围都借用注册代，迭代器还借用范围。缓存成员句柄时必须保留对应注册代，换代后按新代重新查询。访问宿主时还须保持对象和相关插件代码有效。

## 分层边界：type_record、registry、capability

当前 meta 层按公共 API、注册表和能力三类边界分工：

- `meta::type` 是统一类型视图。调用方通过 `meta::resolve<T>()`、冻结代上的 `registry_ref::resolve` 和
  `meta::type::capability<C>()` 查询类型身份、注册数据和能力。
- `meta::registry` 为本代已登记的类型和模块建立索引。静态名称与持久身份可直接从原生描述读取。
  `builder.type<T>()` 显式提交声明，`builder.extend<T>()` 提交扩展。若扩展目标尚未登记，构建时会创建登记记录。
- CAORS 从固定的规范适配生成类型的固有能力。外部协议和覆盖绑定由 Builder 显式安装，随注册代持有。

协议查询优先使用所属注册代选定的绑定，再使用适用的静态绑定。类型上的描述数据由 `type.metadata().find<T>()` 查询。

设计约束：

- C++ 类型事实只保存可由 `T` 推导的能力，不保存反射属性、序列化属性配置或对象注册数据。
- registry 保存注册后事实、metadata 和动态 capability，不复制未注册 C++ 类型视图中的布局、子类型和内置 ops 数据。
- static capability 不应承担用户插件协议；它适合编译期可见、进程内静态生命周期的模块能力。
- 显式能力绑定只在所属注册代内生效。按名称或持久身份查找类型，需要该代已登记记录且对应的键非空。

跨 EXE、DLL 和插件边界使用 meta API 时，同一进程必须只有一个 CAORS runtime。`meta::type`、
property/method view、`any`、`any_ref`、容器 view、capability facade 和 raw ops 都是当前 runtime
内的进程内对象，不是稳定 ABI 数据包。完整约束见 [module-boundary.md](module-boundary.md)。

CAORS 在固有类型描述中装配规范适配。领域模型在宿主创建的 Registry 中显式登记；同一原生类型在不同翻译单元使用相同的固有描述。

## 内部结构：type_record 和 ops

每种原生对象类型共享一份静态描述，保存 ID、布局、存储和赋值操作、固有能力及包装关系。原生名称优先使用静态声明，容器或指针还可以根据组成类型生成默认名称。原生 GUID 读取独立的静态声明。注册记录借用这个描述，持有本代的属性、方法和显式能力绑定。描述符内部统一通过 `resolve_name(proposed)` 处理注册名与原生默认名，缓存只保存原生默认名。
显式注册名称或 GUID 与对应的静态声明冲突时，提交返回 `meta::registration_errc::inconsistent_type`。组合名称只作为默认值，例如可以在一个注册代把 `std::vector<int>` 登记为 `game.scores`，该代按 `game.scores` 查找，无上下文的 `meta::resolve<std::vector<int>>().name()` 仍返回 `std.vector<i32>`。

省略注册名且类型缺少声明名、组合名时，`builder.type<T>(id)` 和 `builder.extend<T>()` 使用去除顶层 cv/ref 后的编译器名称。其拼写来自 `caors::compiler_type_name<std::remove_cvref_t<T>>()`。
registry 重复遇到同一 `type_id` 时还会逐项比较布局、值操作可用性、类型语义和
固有能力的协议 ID 及绑定可用性；模型不同返回 `meta::registration_errc::inconsistent_type_model`，一致模型保持
`meta::registration_errc::duplicate_id` 语义。
通过 `type.capability<C>()` 查询协议。原生布局通过 `type.size()` 和 `type.alignment()` 查询。

- `type.storage_ops()` 借用 `caors::storage_ops`，提供析构、可选的复制构造与无异常搬迁。析构可能抛异常的类型仍可通过 `any_ref` 借用，其存储表为空。
- `type.native_ops()` 借用 `meta::native_type_ops`。值初始化在未初始化的目标存储上构造对象，复制赋值和移动赋值作用于已有对象。各操作按类型支持情况提供。
- `meta::any` 通过 Core 存储管理自身构造的对象。满足大小、对齐和无异常搬迁要求的小对象内联存放，其余对象使用内存资源分配。显式复制可指定目标资源。使用自定义资源工厂创建的对象由对应的释放回调销毁。

序列的批量遍历、替换由选中的 `cap::sequence` 绑定提供。带 GUID 的整批替换还须匹配 `cap::sequence_identity`。
`cap::associative` 与 `cap::set` 分别提供符合自身键策略的查重和替换操作。冻结 Plan 在编译时取得这些操作。
覆盖标准绑定的元素映射、键视图或类型配置后，原模型的批量操作自动失效；适配器可以在绑定上提供自己的选择函数。
手工装配绑定时，`data.select_bulk(binding)` 可返回本绑定的操作表，或返回空指针表示不提供。映射和集合的整批恢复需要同时提供 `first_duplicate` 与 `replace`，前者使用目标容器的键等价规则，返回首个冲突下标或键数。身份序列的 `data.select_replace(sequence, identity)` 还接收位置绑定，只有两者描述同一组元素时才应返回安装函数。自定义表及其回调应活过借用该绑定的注册代。调用方和共享库须用同一版能力头文件重新编译。

`meta/detail/type/descriptor_model.h` 从 C++ 类型生成原生描述。`meta/detail/type/type_record.h` 定义原生描述与注册代共用的记录类型。`meta::type` 借用一份记录和可选的注册表。默认记录内嵌在静态描述中，不分配详情。有效草稿在创建时分配登记节点，提交成功仅转移所有权，丢弃或查重失败的草稿也会承担这次分配。自定义资源须活过所有草稿及其注册代。保留跨调用使用的注册代视图时，调用方须持有对应的 `registry_ref`。
