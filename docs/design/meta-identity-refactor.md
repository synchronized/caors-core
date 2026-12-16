<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Identity 与 Meta 重构规格

本文给实现者和评审者定义目标行为、迁移顺序及验收条件。基线为 main 的 `06f7622a217a`。实现记录见本文第 6 节，当前用法见 [Meta 参考](../reference/meta.md)。本文修订 [GC-A02](data-meta-serialization.md) 的类型归属和登记入口，保留其持久身份语义。具体布局、内部文件名和性能方案可由原型调整。

## 1. 要解决的问题

- 只依赖 Identity 的资产目录也要能保存持久类型身份。普通实例 GUID 误传给类型查询时，调用方应得到编译错误。
- 游戏模块可按任意依赖顺序提交声明。构建失败后可补交再试，读者只能看到完整的一代。
- 反射视图常被属性、方法和值对象按值携带。将 `meta::type` 限为两个指针，同时保留未登记类型的固有能力和所属代。
- 修改类型索引时，只需要在一处维护插入和撤销的一致性。新增冻结校验不应改动公共视图。

不引入新顶级模块、通用强 ID 框架、自动发号器或运行时注销。保留现有内存资源、错误模型和持久数据格式。新增业务能力与本次迁移分开评审。

## 2. 身份与公共接口

### 2.1 身份从声明到存档

| 用途 | 目标类型 | 规则 |
| --- | --- | --- |
| 进程内原生类型 | `caors::type_id` | 保留现有运行时身份域，不能写作持久键 |
| 持久类型 | `caors::stable_type_id` | 由声明或宿主明确提供，重命名不改变已有身份 |
| 实例、资源及通用 GUID 标量 | `caors::guid` | 保持原义。协议标签、版本、指纹逐字段核对 |

在 `include/caors/identity/stable_type_id.h` 定义值类型。复用现有显式构造、`value()`、空值判断、比较和散列，保证可平凡复制、与 GUID 等大、双向无隐式转换。默认 nil 表示未指定。解析和字面量如需提供则复用 GUID 实现。Identity 单独安装后无需包含或链接 Meta。

以 `type_declaration_traits<T>::value.stable_id` 作为唯一声明点，`caors::declared_stable_type_id<T>()` 去除 cv/ref 后读取，未声明返回 nil。原生描述读取一次，登记时结合宿主输入确定该代的有效身份。宿主提供的值只写入该代，不能回写静态描述。禁止从显示名、地址或运行时 ID 推导。名称和身份合并为同一份声明。

| 声明 | 提交 | 结果 |
| --- | --- | --- |
| nil | nil 或省略 | 运行时类型，不建持久索引 |
| A | nil 或省略 | A |
| nil | B | 本代使用 B |
| A | A | A |
| A | B，且 A ≠ B | `inconsistent_type`，候选不入库 |

不同类型占用同一非空身份仍报告重复身份。第一轮保留现有 `duplicate_guid` 错误值及诊断顺序。另行评估枚举改名，避免无关破坏。跨代持久一致性由声明或宿主目录保证，单个 Registry 无法检测另一代的宿主输入。

### 2.2 调用方迁移

以下为统一入口的四种调用形式，四行分别代表独立选择。省略名称沿用默认命名，显式名称沿用声明名冲突检查。

```cpp
builder.type<Player>();
builder.type<Player>("Player");
builder.type<Player>(stable_id);
builder.type<Player>(stable_id, "Player");
```

| 基线入口 | 目标入口或迁移动作 |
| --- | --- |
| `meta::stable_type_id`、`type_guid_traits<T>` | 移入 Identity，特化改用 `caors::type_declaration_traits<T>` |
| `declared_type_guid<T>()`、Meta 下的声明读取 | `caors::declared_stable_type_id<T>()` |
| `builder.stable_type<T>(id, name)` | `builder.type<T>(id, name)`。宿主显式身份不得在迁移时省略 |
| `builder.type<T>(guid::nil(), name)` | `builder.type<T>(name)` |
| `builder.type<T>(raw_guid, name)` | 外部边界显式构造 `caors::stable_type_id{raw_guid}` |
| `registration::type_<T>(registry, name)` | 将模块参数改为 `registry_builder&`，用 `builder.type<T>(name)` |
| `type.guid()`、按原始 GUID 查询 | `type.stable_id()`、`registry_ref.resolve(stable_id)`，仅在 GUID 边界取 `.value()` |
| 直接写 Registry 后 `freeze()` | 每个声明检查 `commit()`，在组合根检查 `build()` 并持有返回的 `registry_ref` |

保留 `module()` 和 `extend<T>()`。不另设同义注册函数。删除旧入口前逐项迁移枚举值注解、嵌套类型、单继承及多继承、读写访问器、构造和工厂、批量诊断。属性和方法统一用模板实参绑定成员，运行期选择由调用方分派，见[迁移指南](../guides/type-registration.md#从旧版迁移)。按 ID 声明的基类仅提供身份关系。依赖检查从直接提交移到构建时，调用者必须处理两阶段错误。

## 3. 生命周期与对象边界

### 3.1 两指针视图

视图布局为 `const registry* registry_` 和 `const detail::type_record* record_`。视图借用数据，不持有共享所有权。有效记录必有原生描述，登记附加数据可以为空。

| 来源 | Registry | 记录 | 可观察结果 |
| --- | --- | --- | --- |
| 默认构造、未命中的按键查询 | 空 | 空 | 无效视图 |
| `meta::resolve<T>()`，有原生描述 | 空 | 静态原生记录 | 固有能力 |
| `r.resolve<T>()`，本代未登记 | r 所属代 | 静态原生记录 | 固有能力，保留本代上下文 |
| `r.resolve<T>()`，本代已登记 | r 所属代 | 本代登记记录 | 本代名称、身份、成员和显式能力 |

静态描述内嵌完整的默认 `type_record`，允许仅持描述的 `r.resolve(source)` 重新绑定。命中目标代时使用目标记录，未命中时只回退到原生描述，不携带源代注解或宿主身份。无可用描述时返回空视图。回退不插入记录、不为记录分配内存，名称首次驻留另计。上下文相等继续比较有效性、所属代与运行时 ID，不比较记录地址。

原生描述和注册表分别拥有同一种 `type_record`。默认记录持有原生 ID 和持久身份，按需解析名称。它不取得注册代资源，不分配登记详情。登记记录持有本代名称和身份，并借用原生描述。通过比较记录地址与描述内嵌记录的地址判断是否登记，不能根据注册表指针或成员数量推断。复制描述时须重建默认记录与描述之间的关联。两种记录均平凡析构。显式登记和扩展隐式建档共用工厂，先解析名称并校验持久身份，再在注册代资源上创建地址固定、身份只读的节点。草稿和主表用 `type_record_ptr` 独占节点，主表预留空槽并完成借用索引后才移交指针。索引失败只撤销本次写入，草稿可继续编辑和重试。删除器先销毁按需分配的 `type_details`，再用同一资源释放登记节点。原生记录不交给删除器。此方案改变了内部布局，宿主、插件和运行库需要一起重编译。

借用期间持有对应注册代并保活原生代码，详见[模块边界](../concepts/module-boundary.md)。两个指针节省视图空间，也可能增加一次间接访问，需实测。

类型和模块记录的 `overloads()` 枚举同名重载组，组内的 `methods()` 枚举具体方法。公开句柄仍通过 `methods()` 遍历分组，可直接遍历 `find_overloads(name)` 返回的重载组。

类型、属性、方法和构造记录统一通过 `metadata()` 只读访问注解。普通成员方法通过静态操作表调用，登记参数名、默认值、注解或模块调用目标时才分配 `method_details`。模块函数和闭包由详情持有，模块全局属性只借用变量地址，变量须活过访问。属性的只读借用与可写借用分别检查权限，可写宿主也能请求只读借用。

每条直接基类声明由 [base_record](../../include/caors/meta/detail/type/base_record.h) 保存基类 ID 和 [base_cast_ops](../../include/caors/meta/detail/type/base_cast_ops.h)。`valid()` 要求 ID 有效且只读、可写转换入口同时存在或同时为空。`castable()` 还要求两个入口都存在。冻结索引保留继承深度和目标身份，只对可转换路径保存逐步转换操作。仅按 ID 登记的关系不会阻断其他分支的原生转换。

每个有方法的类型按需创建 `method_store`，模块函数也使用各自的存储。登记阶段按追加顺序保存方法，代理借用组号和组内序号。仅当同名重载交错出现时建立临时下标链。类型移交前、模块冻结前分别按组整理连续区间，保留组首次出现顺序与组内登记顺序。首次登记预留两个重载组。交错重载在容量恰好时复用临时下标链原地换位，需要收缩时直接按最终顺序搬入新空间，继承索引只借用整理后的组。重载组保存名称、区间和首地址，查询无需反查所属类型或模块。

### 3.2 提交、构建与发布

`type_record` 只提供只读查询。未写入详情时，`metadata()` 借用空集合，查询不会创建 `type_details`。`type_draft<T>` 通过共用的 `type_draft_base` 添加成员，代理仅在草稿有效时通过 `property_at`、`method_at` 和 `construction_at` 修改对应成员。类型注解由草稿按需创建，扩展通过受限编辑器追加。

1. 模块通过同一 Builder 写入。草稿检查本地声明、成员重复和身份冲突，成功提交后消耗草稿。允许缺失的依赖稍后提交。构建期由调用者串行协调，不对外发放候选视图。
2. 扩展事务通过 `type_editor` 追加类型注解、本地属性注解和能力。编辑器只借用构建中的登记记录，校验通过后才移交载荷。事务记录每次成功编辑和隐式创建的记录。检查基类、嵌套类型、表示链及能力约束，保留目标、关联类型、属性和冲突来源等诊断。
3. 使用相同资源生成候选索引。失败时丢弃索引，逆序撤销编辑并删除本次隐式记录，归还载荷。显式声明和扩展队列可重试。启用异常时覆盖可恢复的分配失败，不把无异常配置下的致命分配失败承诺为可恢复。
4. 成功后无异常地交付完整索引与记录，构建器交出该代所有权。消费者经安全同步传递 `registry_ref`，并发读取不修改记录。移除旧锁和冻结前分支前，核对代理失效、全部写入口与跨线程发布关系。

### 3.3 实现分工

登记写入需要区分失败原因。调用方需要成功值时用 `result<T>`，否则用 `error`。
[成员下标](../../include/caors/meta/detail/type/member_indices.h)由存储层在插入成功后返回，方法下标包含重载组和组内位置。
无效成员返回 `invalid_field`，只有同名方法的签名重复才返回 `duplicate_method`。上层不得用固定错误代替底层诊断。

只读查询用 `std::optional<T>` 表达可缺省的值，用 `const T*` 表达可缺省的借用对象，
用 `std::span<const T>` 返回连续区间。条件判断返回 `bool`。冻结失败需要定位目标和冲突来源时保留 `build_diagnostic`。

| 位置建议 | 唯一职责 | 约束 |
| --- | --- | --- |
| `detail/type/` | 原生描述、统一记录、登记详情 | 读取路径不依赖具体 Builder |
| `detail/registration/` | 草稿、受限编辑、扩展事务 | 代理按存储层返回的下标定位成员，保留首个错误 |
| `detail/registry/type_store` | 拥有记录及 ID、名称、持久身份索引 | 统一查重、插入、撤销与只读遍历，索引全部就绪才移交候选 |
| `detail/registry/module_store` | 按名称拥有模块记录 | 同名声明追加到同一记录，扩容保持借用有效。每次冻结尝试都重新整理重载组 |
| `detail/registry/registry_state` | 协调模块整理、索引构建和发布 | 仅在索引构建成功后置位私有冻结标记。失败后可继续登记并重试，宿主负责同步移交 |
| `detail/build/` | 跨记录验证、转换路径和成员索引生成 | 构建函数返回详细诊断，禁止发布半成品 |
| `detail/index/` 与 `detail/query/` | 保存派生索引、查询及地址调整 | 返回成员、声明类型和可选路径，视图层负责包装 |

只有模板实例化需要的定义进入安装头，其余放在 `src/caors/meta/detail/`。先保留排序 vector 与二分查找。继承成员按宿主和名称查找，本地范围只枚举本地声明。重复可达祖先与重名属性拒绝构建，派生方法隐藏整组基类重载，独立分支同名需从具体基类查询。按类型切片和小集合线性扫描仅作后续对照实验。

## 4. 开发顺序与验收

各阶段按依赖顺序推进。每批保持库内消费者可构建，跨模块签名切换与依赖它的调用方同批交付。先迁移、再清理旧入口，过渡层不形成第二套逻辑。

| 阶段 | 修改范围 | 进入下一阶段的条件 |
| --- | --- | --- |
| 0 基线 | 盘点 Identity、Math Integration、Meta、Serialization、插件、示例及安装消费者 | 固定现有错误码、跨代回退、扩展重试和存档样本。记录相同构建配置下的布局、分配与查询基线 |
| 1 身份 | 迁移值类型、散列、声明读取、Math 特化和安装头 | 独立 Identity 消费者编译。检查 cv/ref 归一化、nil、散列一致性、GUID 双向不可隐式转换和跨翻译单元一致性 |
| 2 身份贯通 | 迁移描述、类型记录、Registry 键、诊断、计划和 Codec | 跑完身份矩阵。重命名后按旧 ID 命中。旧样本新读、新写旧读，比较既有格式与 nil，实例 GUID 原样往返 |
| 3 登记收口 | 补齐四种重载和旧入口能力，迁移 batch、enum、插件与全部调用者 | 编译正反例覆盖全部重载、普通 GUID 误传和空花括号歧义。缺基类可补交，重复扩展可定位。清理旧接口后无残余写路径 |
| 4 构建与发布 | 抽取 type_store，隔离候选与只读 Registry | 分别使主键、名称、稳定键插入及索引构建失败，检查无残留、可重试。旧代读取不受新代失败影响 |
| 5 视图 | 切换双指针记录与原生回退，迁移类型访问辅助函数及嵌入视图 | 断言 `sizeof(meta::type) == 2 * sizeof(void*)` 及平凡复制。覆盖四种状态、跨代重新绑定、空成员登记、移动与扩容、跨 DLL 查询 |
| 6 索引与整理 | 分离构建算法、运行期索引、查询和扩展撤销，最后移动文件 | 验证多继承路径、虚基类、分支歧义、重载隐藏、属性地址调整和不可移动注解恢复。支持的异常开关配置均编译并跑相关回归 |
| 7 集成 | 重建安装包、宿主、插件及所有嵌入视图的消费者 | 复核旧符号、公共头、示例、参考、升级指南和 CHANGELOG。记录同配置对照数据及未覆盖平台 |

优先复用[注册上下文测试](../../tests/meta/registry/context_test.cpp)、[计划身份测试](../../tests/serialization/value/plan_guid_test.cpp)和[已安装消费者](../../tests/installed_package/consumer/stable_type_id.cpp)。在同一工具链和输入下比较登记与构建分配、原生解析、本地及继承成员命中与未命中，区分显式资源和全局分配。记录原始结果，退化要能归因后再决定是否调整索引。

## 5. 交付边界

命名空间、强类型签名、直接注册入口以及视图布局均涉及兼容变化。按 [API 稳定性政策](../reference/api-stability.md) 单独说明源码迁移、二进制重建和存档兼容。禁止新旧布局的宿主与插件混用。若无法证明读路径安全发布，保留同步。若旧数据样本不兼容，先定位字段与编码差异，再单独评审格式迁移。发布范围与实测结果由对应版本和评审记录承接。

## 6. 实现与验证记录

本轮覆盖阶段 1 至 7。接口用法见[类型注册与初始化](../guides/type-registration.md)。为便于隔离本轮改动，阶段 2 至 7 的实测对照使用已完成 Identity 迁移的 `5a784b4a`。下表后的基准和 Linux 结果来自早期迁移阶段。后续已移除旧 Identity traits 和 Meta 类型别名，统一使用 [类型声明与规范标量表](../reference/traits.md) 中的接口。直接写 Registry、独立类型和枚举构建器、原始类型 GUID 重载均已移除。

| 职责 | 实现位置 |
| --- | --- |
| 统一声明、成员代理和批次 | [registry_builder](../../include/caors/meta/registry_builder.h)、[type_draft](../../include/caors/meta/registration/detail/type_draft.h)、[type_draft_base](../../include/caors/meta/registration/detail/type_draft_base.h) |
| 原生描述与可选登记详情 | [type_descriptor](../../include/caors/meta/detail/type/descriptor.h)、[type_record](../../include/caors/meta/detail/type/type_record.h)、[type_details](../../src/caors/meta/detail/type/type_details.h) |
| 记录所有权与三类键 | [type_store](../../src/caors/meta/detail/registry/type_store.cpp) |
| 受限编辑、扩展应用与失败撤销 | [type_editor](../../src/caors/meta/detail/registration/type_editor.h)、[type_edit](../../src/caors/meta/detail/registration/type_edit.cpp)、[extension_transaction](../../src/caors/meta/detail/registration/extension_transaction.cpp) |
| 发布顺序、跨记录校验与成员索引构建 | [publish](../../src/caors/meta/detail/build/publish.cpp)、[validation](../../src/caors/meta/detail/build/validation.cpp)、[member_index](../../src/caors/meta/detail/build/member_index.cpp) |
| 模块存储和冻结 | [module_store](../../src/caors/meta/detail/registry/module_store.cpp)、[registry_state](../../src/caors/meta/detail/registry/registry_state.cpp) |
| 派生索引和只读查询 | [runtime_index](../../src/caors/meta/detail/index/runtime_index.cpp)、[registry_query](../../src/caors/meta/detail/query/registry_query.cpp) |

### 运行结果

Linux x86-64、GCC 14.2、C++20、共享库 Debug，开启示例与基准。两组都使用 `-g0 -Wno-error=mismatched-new-delete`，保留 GCC 对协程测试的配对分配警告。仓库 CTest 148/148，独立安装消费者 32/32，包含插件、组件、独立进程和无异常消费者。对 36 个 Meta 实现文件另行执行 `-fno-exceptions -fsyntax-only`。未覆盖其他平台、编译器和整库禁用异常链接。

以两个版本各自编译并链接的 [stable_type_id 消费者](../../tests/installed_package/consumer/stable_type_id.cpp) 交叉执行 write 和 read。两种顺序都能按原身份解析更名后的类型，JSON 文件逐字节一致。此项只验证该身份标量样本，其他格式使用仓库回归测试。

### 空间与查询

运行 `caors_benchmarks 10000`，表中布局及分配量单位为字节。登记样本均含 32 个类型、96 个节点，统计显式资源，释放后存活量为零。

| 项目 | 对照 | 本轮 |
| --- | ---: | ---: |
| type | 24 | 16 |
| property | 64 | 48 |
| method | 40 | 32 |
| property_accessor | 48 | 40 |
| 空注册表内部状态 | 472 | 440 |
| 属性登记净分配（均 230 次） | 41296 | 41552 |
| 方法登记净分配（均 294 次） | 38992 | 39248 |

登记节点的统一记录增加一个指向登记详情的指针，两个样本均增加 8 字节/类型。代价集中于注册代，类型视图每份减少 8 字节。

独立对照用一个含 int 属性和无参方法的基类及一个单继承派生类。两版各自使用模板成员声明、空持久身份、预驻留名称。构建器创建与声明阶段显式资源分配均为 15 次（1736 → 1720 字节），构建阶段均为 6 次（288 字节）。独立计数的普通全局 `operator new` 分别为 1 次和 0 次，不包括对齐分配等其他入口。查询期间两个计数均无增长。

每项循环 100000 次，五轮取每次调用的中位耗时，单位 ns。继承查询使用 `include_bases`。这是 Debug 小样本，单轮有波动，不能据此推断发布版本性能。继承属性未命中和继承方法命中略慢，保留按宿主和名称排序的连续索引与二分查询，待优化构建下按成员数量分组复测。

| 查询 | 对照 | 本轮 |
| --- | ---: | ---: |
| 原生解析 | 20.6 | 19.2 |
| 本地属性命中 | 197.9 | 165.1 |
| 本地属性未命中 | 53.3 | 55.9 |
| 继承属性命中 | 450.2 | 429.5 |
| 继承属性未命中 | 254.1 | 265.4 |
| 本地方法命中 | 42.3 | 36.7 |
| 本地方法未命中 | 52.6 | 45.8 |
| 继承方法命中 | 305.0 | 316.3 |
| 继承方法未命中 | 287.1 | 267.4 |
