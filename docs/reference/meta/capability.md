<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 能力查询与自定义绑定

## 普通入口：facade 和 view

普通业务代码优先使用公开 facade，而不是直接操作内部 `type_record` 或 raw ops：

- 类型查询使用 `meta::resolve<T>()` 或冻结代上的 `registry_ref::resolve`。
- 类型级顺序容器查询使用 `type.capability<meta::cap::sequence>()`，通过 Facade 读取元素描述和定长信息。
- 实例级查询使用 `ref.capability<meta::cap::sequence>()`，成功时通过 `view->at(i)` 访问元素位置。
- 跨 meta / object 的高层访问优先使用 `meta::type`、`meta::any_ref` 和对象模块自己的
  `objects::*` 入口。
- 公开 capability facade 不直接暴露 `void*`。需要返回未知类型值时使用 `meta::any`，
  需要引用已有对象时使用 `meta::any_ref` 或绑定后的 `*_view`；`void*` 只用于底层
  `*_ops`、model 和 `meta::detail` helper。

## 序列能力的查询与装配

包含 `caors/meta/cap/sequence.h` 后，`type.capability<meta::cap::sequence>()` 返回
`sequence_facade`。它可查询元素类型和固定长度。Facade 绑定同一注册代、同一原生类型的
`any_ref` 后得到 `cap::sequence_view<Access>`，其 `at(i)` 返回按下标重新定位的元素位置。
`as_const()` 保留同一份绑定并降为只读。也可直接使用 `host.capability<meta::cap::sequence>()`。

稳定 GUID 由 `caors/meta/cap/sequence_identity.h` 中的独立协议提供。普通序列只需实现
`sequence`。适配者在对应能力目录提供强类型 Traits，通过 `model<C, Traits>`
生成绑定。注册表可为同一协议整体覆盖固有绑定。

## 映射与集合

`meta::cap::associative` 和 `meta::cap::set` 的公共入口分别为 `caors/meta/cap/associative.h` 和
`caors/meta/cap/set.h`。两者都支持按宿主的比较器或哈希等价关系检查键，键必须与绑定的原生类型和注册代相符。
映射的 `find(key)` 返回拥有键副本的位置。删除键后位置暂不可用，重插等价键后可重新访问。
`visit` 同步传递只读借用，回调返回 false 停止，遍历期间禁止修改容器结构。
可写映射的 `insert(key, std::move(candidate))` 在成功时消费候选，可写集合的 `insert(key)` 复制键。

## 可空值

`caors/meta/cap/optional.h` 提供 `meta::cap::optional`。通过该协议取得的
`view.value()` 保存元素位置，即使宿主为空也可创建。位置的 `set` 仅修改已有值。
`view.emplace(std::move(candidate))` 重建元素，成功后清空候选。`view.reset()` 销毁当前元素。
重建后应从位置重新取得借用，先前的指针随原元素寿命结束而失效。

## 分支值

`caors/meta/cap/variant.h` 提供 `meta::cap::variant`。Facade 按下标查询候选类型。
View 的 `index()` 在 valueless 状态返回空；`value()` 固定当前分支的下标。
`alternative(i)` 可在该分支尚未激活时创建位置。切换分支后，原位置暂不可用；
切回同一下标后可从位置重新借用当前值。所有候选均能安装时，标准适配才提供切换操作。

## 身份引用

`caors/meta/cap/identity_reference.h` 提供单 GUID 引用协议。领域适配声明宿主类型、
具有共享原生身份的域标记类型、声明目标类型及强类型读写函数。通过
`model<identity_reference, Traits>::make()` 生成绑定，使用 Registry Builder 显式登记。
Facade 的 `domain()` 返回进程内共享类型 ID，`target_type()` 在宿主注册代内查询声明目标。
View 读取或写入宿主保存的 GUID，nil 表示空引用；目标解析与加载由领域处理。

## 原生表达

`caors/meta/cap/representation.h` 提供纯类型级协议。用 `type.capability<meta::cap::representation>()` 取得
Facade，分别通过 `can_encode()` 和 `can_decode()` 查询方向。调用 `to_representation` 或
`from_representation` 时传入同代、精确原生类型的借用，返回拥有转换结果的 Any。
强类型适配可返回原生值或 `result<T>`。显式登记的表示类型链在注册表冻结时检查循环。

#### 能力协议与绑定

- Contract 声明 `ops_type` 和 `facade_type`。需要额外配置时声明 `data_type`，需要绑定实例时声明 `view_type<Access>`。
- `cap::binding<C>` 把函数表和配置作为整体保存。`type.capability<C>()` 取得 Facade，`ref.capability<C>()` 取得绑定到宿主的只读 View。
- 内置协议由 `cap::model<C, Traits>::make()` 生成绑定。Proxy 生成的外部协议提供 `C::model<T>::make()`。两者都可通过类型 Builder 显式登记。

类型可以同时拥有多种能力。用 `type.capability<C>()` 分别查询，Optional 的元素类型由 `cap::optional` 描述。

二元组和 tuple-like 类型通过 `meta::cap::tuple` 的绑定视图访问。元素类型在宿主所属注册表中解析，函数表由 Meta 内部管理。

内置类型描述按固定的协议集合生成固有绑定。外部模块通过 `builder.type<T>(id).capability<C>(binding).commit()` 向目标注册代安装扩展。该代绑定整体优先；其他注册代仍使用各自的绑定。协议标识 `meta::cap::contract_id<C>()` 直接返回 `type_id_of<C>()`。模块通过内建协议或已显式绑定的共同 Contract 类型查询，多个协议可复用同一函数表类型。诊断名称、稳定 GUID 和版本可通过 `meta::cap::contract_traits<C>` 定义，使用 `meta::cap::contract_info_of<C>()` 读取。

序列元素、映射键值、元组元素和变体分支各自由对应能力描述。关联类型在宿主的注册代中解析。属性保存声明类型的视图，因此容器和包装类型无需
自身注册为 meta 类型。未注册类型不会拥有反射属性、对象工厂或序列化 Schema 元数据；如果
类型声明了静态名称或 GUID，`type.name()` 和 `type.stable_id()` 可以分别读取。
无静态名称的未注册业务类型名称为空，但仍可通过属性、`any` / `any_ref` 或嵌套容器元素携带的
`meta::type` 使用布局、值操作和运行期视图能力。

`caors::type_declaration_traits<T>` 只提供静态声明，不会自动向注册表插入记录。需要反射属性、基类关系或对象工厂时，通过 `builder.type<T>()` 登记。仅需追加类型注解或能力时，可使用 `builder.extend<T>()`。

## 自定义 capability

外部扩展定义自己的 Contract，把操作和可选配置组成 `cap::binding<C>`，通过类型 Builder 提交。类型查询与实例绑定复用所属注册代选定的同一份 Binding。描述性数据通过 `metadata().find<T>()` 查询。

包含 `caors/meta/cap/sequence.h` 后，可将顺序容器的类型级 facade 绑定到具体实例。

```cpp
std::vector<int> values{1, 2, 3};

auto sequence = caors::meta::resolve<std::vector<int>>().capability<caors::meta::cap::sequence>();
auto view = sequence.bind(caors::meta::make_any_ref(values));
```

自定义协议用 Contract 声明 `ops_type` 和 `facade_type`。纯类型级协议可直接在 `meta::cap::facade_base<C>` 的派生类上提供查询。需要访问对象时，再声明 `template <meta::cap::access A> using view_type`，并让视图继承 `meta::cap::view_base<C, A>`。将函数表和可选配置作为一份 `meta::cap::binding<C>` 登记。`type.capability<C>()` 取得类型句柄，`ref.capability<C>()` 绑定只读视图，写入须显式请求 `cap::access::read_write`。[创建器与矩阵示例](../../../tests/meta/capability/capability_test.cpp)

推荐优先使用 Proxy 风格的 convention builder。它把“成员名”和“函数签名”分开描述，用户不需要手写
`ops`、`view`、调用参数名或 model：

```cpp
matrix make_matrix();

CAORS_META_DEF_MEM_DISPATCH(matrix_rows, rows);
CAORS_META_DEF_MEM_DISPATCH(matrix_columns, columns);
CAORS_META_DEF_MEM_DISPATCH(matrix_get, get);
CAORS_META_DEF_MEM_DISPATCH(matrix_set, set);
CAORS_META_DEF_TYPE_DISPATCH(matrix_create, create);
CAORS_META_DEF_FREE_TYPE_DISPATCH(matrix_make, make, &make_matrix);

using matrix_capability =
    caors::meta::cap::proxy::builder::add_convention<matrix_rows, std::size_t() noexcept>::
        add_convention<matrix_columns, std::size_t() noexcept>::
            add_convention<matrix_get, int(std::size_t, std::size_t)>::
                add_convention<matrix_set, void(std::size_t, std::size_t, int)>::
                    add_type_convention<matrix_create, matrix()>::
                        add_type_convention<matrix_make, matrix()>::build;

caors::meta::registry_builder builder;
auto status = builder.type<matrix>(caors::stable_type_id{caors::guid::literal("c27008ca-233a-405d-811d-8509dc983758")})
    .capability(matrix_capability::model<matrix>::make()).commit();
if (status.failed())
  return;
auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
auto type = registry.resolve<matrix>();
auto capability = type.capability<matrix_capability>();
auto created = capability.create();
auto made = capability.make();

matrix value{};
auto host = caors::meta::make_any_ref(type, value);
auto view = host.capability<matrix_capability, caors::meta::cap::access::read_write>();
if (view) view->set(1, 1, 42);
```

使用 dispatch 宏声明约定后，调用 `C::model<T>::make()` 生成绑定，再传给类型 Builder 的 `capability(...)`。要求写入的成员通过可写视图访问。

实例查询 `host.capability<C>()` 默认只读。Proxy 保留约定声明的成员名，只读视图调用需要可写宿主的成员时，
跳过调用并返回默认值（`void` 直接返回）。需要写入时显式请求 `cap::access::read_write` 并检查绑定结果。
显式命名生成的视图时使用 `C::view_type<A>`。

`CAORS_META_DEF_TYPE_DISPATCH(dispatch_type, member_name)` 定义类型级 dispatch。`add_type_convention`
会把同名静态成员函数接到类型级 facade 上，适合 `create()`、固定形状、类型级配置查询这类不需要绑定实例的能力。
如果类型级函数来自全局函数或自由函数，使用
`CAORS_META_DEF_FREE_TYPE_DISPATCH(dispatch_type, facade_method, function_pointer)`，第三个参数通常写
`&function_name`，生成的 facade 方法名由第二个参数决定。底层也提供
`caors::meta::cap::proxy::free_function_dispatch<&function_name>` 作为函数来源扩展点，但它本身不生成具名 facade
方法，普通用户优先使用宏。扩展模板可以通过约定的 `dispatch_type` 取得分派类型，通过 `convention_ops::slot_type<I>` 取得第 I 个槽位的类型。
当前版本不处理重载自动选择，遇到重载成员时仍需要后续更完整的 Proxy DSL 或显式 model。
手写协议同样使用完整 Binding 登记，可以携带针对每个注册类型的只读配置。
