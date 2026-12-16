<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 类型名称与身份

## string_name

Meta 注册使用 `string_name::intern(text)` 保存名称，按文本查找已有类型、属性和方法使用 `string_name::find(text)`。查找未登记的文本不会扩大进程驻留池。名称的所有权、排序以及跨 DLL 使用约束见[驻留名称参考](core.md#string_name)。

## type_id

`type_id` 是单一 CAORS Runtime 内递增的运行期类型编号，零表示无效。Identity 和 Meta 共享同一类型编号表。通过 `<caors/identity/type_id.h>` 的 `caors::type_id_of<T>()` 可直接取得编号，无须先登记反射信息。
查询忽略顶层 cv/ref，保留指针目标和模板实参的限定符。`void` 返回无效编号。

普通类型的编号属于当前二进制映像的本次加载。同一类型跨翻译单元共用一个槽位，实际卸载后重新加载会获得新的私有编号。两个插件可以在同一注册表登记各自的同名 C++ 类型，注册名称仍须各自唯一。

```cpp
caors::type_id id = caors::type_id_of<player>();
```

以下使用 `return;` 的登记片段放在返回 `void` 的函数中，失败时提前返回。实际接入时应保留提交错误和构建诊断，见[类型注册指南](../guides/type-registration.md#显式初始化)。

```cpp
struct player {};
caors::meta::registry_builder builder;
if (builder.type<player>("game.player").commit().failed())
  return;
auto result = builder.build();
if (!result)
  return;
const auto& registry = result.value();
const auto id = registry.resolve("game.player").id();
const auto registered = (*registry).find_type<player>();
const auto by_id = registry.resolve(id);
if (!registered || !by_id.same_context_type(registered))
  return;
```

`type_id` 适合当前进程内的运行期查找，不适合作为序列化长期稳定 ID。需要长期稳定身份时使用
`stable_type_id`。

共同业务类型和自定义能力在首次查询前绑定宿主签发的键。Runtime 提供基础标量、GUID、驻留名称和底座内建协议的身份；具体容器类型按普通类型处理。插件与宿主须使用一致的类型定义、工具链、ABI 并共享同一 Runtime。[插件绑定示例](../guides/plugin-integration.md#共享原生类型)

这里的 `registry` 是持有注册代的 `registry_ref`。`(*registry).find_type<T>()` 和 `registry.resolve(id)` 只查已登记记录，未命中时返回空视图。需要在未登记时回退到原生描述，可用 `registry.resolve<T>()`。使用这些视图期间须保留注册代所有者。

## 按 GUID 登记类型

使用 `caors::stable_type_id` 表达持久类型身份。已有 GUID 可以在输入边界显式转换。

```cpp
constexpr caors::stable_type_id id{caors::guid::literal("5ed39a97-7b20-4d87-86ac-e62a4a615b10")};
if (builder.type<player>(id, "game.player").commit().failed())
  return;
```

省略身份时使用原生声明，未声明则为 nil。不要用类型名、运行期编号或哈希值生成持久身份。

## 持久类型身份

包含 `caors/identity/stable_type_id.h` 即可使用 `caors::stable_type_id`。声明查询包含 `caors/identity/type_declaration.h`，使用 `caors::declared_stable_type_id<T>()`。
默认构造得到 nil，表示未指定。用 `caors::declared_stable_type_id<T>()` 读取[类型声明](traits.md)，
或显式构造并传入宿主指定的类型 GUID。复制和比较无需分配。
`std::hash` 用于进程内容器，持久化使用 `value()` 取得原 GUID。

`registry_builder::type<T>(id, name)` 沿用现有注册冲突检查。
`type::stable_id()` 读取已登记或原生声明的身份，`registry_ref::resolve(id)`
在当前代查找，空值或未命中返回空视图。重命名时保留同一声明，跨代必须重新绑定。
原生 type_id、对象实例 GUID、版本和契约指纹各自独立。

为兼容既有记录和离线消费者，`value_record::type`、`schema_record::type`、
`record_revision::type` 仍保存 GUID，在反射边界显式转换。历史归档不改写。
引入 `caors/serialization/cap/codec/stable_type_id.h` 并通过
`builder.extend<stable_type_id>().capability(serialization::cap::codec::of<stable_type_id>()).commit()`
登记后，冻结计划按 GUID 标量保存身份，保留 nil，读取不隐式加载模块。
见[独立进程读写](../../tests/installed_package/consumer/stable_type_id.cpp)。
