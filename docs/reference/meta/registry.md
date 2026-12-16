<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 注册表与冻结

## 显式注册表

登记类型和查询登记记录时显式传入注册表。同一个 C++ 类型可以在两个注册表中独立登记。

```cpp
caors::meta::registry_builder builder;
if (builder.type<actor>("game.actor").commit().failed())
  return;
auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
auto type = registry.resolve<actor>();
```

`meta::resolve<T>(*registry)` 为尚未登记的类型生成属于该注册表的原生视图；无参 `resolve<T>()` 返回无注册代的原生视图。

## meta::registry

构建器统一接收类型、枚举、模块和扩展。宿主检查各次提交结果，调用 `builder.build()` 校验跨类型依赖并生成只读索引。完整流程见[类型注册指南](../../guides/type-registration.md#显式初始化)。

成功后持有 `registry_ref`。用 `*generation` 借用只读注册表，按 ID、名称或持久身份查找已登记类型。一个类型可在不同代拥有不同的元数据。

`registry_options::internal_resource` 提供 Registry 的长期存储，资源须覆盖整个 Registry 的寿命。

属性和方法范围借用所属注册代。方法匹配、默认参数补全和内建转换使用调用选项中的 scratch
资源，为空时使用线程局部临时资源。同步调用结束后 scratch 会回滚，任何返回的 `meta::any`、参数值或
异步状态都不得引用其中的数据。

注册表维护几类索引和类型记录：

- `type_id -> 内部 meta 类型记录`：运行期主索引，保存注册记录、父类转换、
  属性、方法、enum 值、metadata 和 capability。
- `type_name -> type_id`：名称查询索引，可选。
- `stable_type_id -> type_id`：稳定身份查询索引，可选。

注册失败返回 `caors::error`，可直接与 Meta 注册错误枚举比较。

- `meta::registration_errc::invalid_type`：类型描述无效。
- `meta::registration_errc::duplicate_id`：同一个运行期类型记录已注册。
- `meta::registration_errc::duplicate_name`：同一个名称已注册。
- `meta::registration_errc::duplicate_guid`：同一个非 nil 稳定 GUID 已注册。
- `meta::registration_errc::missing_base`：基类未注册。
- `meta::registration_errc::missing_type`：nested 类型或其它被引用类型未注册。

业务代码使用 registration builder 注册类型数据和模块扩展：

```cpp
struct object_factory_meta {
  bool constructible = false;
};

auto status = builder.type<actor>("game.actor")
    .property<&actor::id>("id")(caors::serialization::field{})
    .metadata(caors::serialization::record{})
    .commit();
if (status.failed())
  return;
```

## 注册表的所有权

宿主持有 `meta::registry_ref`，在发布后查询属性或方法。返回的类型、属性、方法视图借用该注册表。

```cpp
caors::meta::registry_builder builder;
auto status = builder.type<actor>("game.actor")
    .property<&actor::id>("id")
    .commit();
if (status.failed())
  return;
auto registry = builder.build().value();
auto reflected = registry.resolve<actor>();
```

宿主应检查提交和构建结果，见[注册失败处理](../../guides/type-registration.md#注册失败处理)。

注册失败返回 `caors::error`，可直接与 Meta 注册错误枚举比较。

- `meta::registration_errc::invalid_type`：类型描述无效。
- `meta::registration_errc::invalid_argument`：传入无效实参，例如模块属性或函数的空指针。
- `meta::registration_errc::invalid_field`：类型或模块成员描述无效，例如属性名、方法名为空，或方法形参选项不匹配。
- `meta::registration_errc::duplicate_id`：同一个运行期类型 id 已注册。
- `meta::registration_errc::duplicate_name`：同一个名称已注册。
- `meta::registration_errc::duplicate_guid`：同一个非 nil 稳定 GUID 已注册。
- `meta::registration_errc::duplicate_field`：同一个类型或模块内存在重复属性名。
- `meta::registration_errc::duplicate_method`：同一个类型或模块内存在同名且签名相同的方法。不同签名可组成重载集。
- `meta::registration_errc::inconsistent_type`：目标类型已存在，但 meta 类型信息不一致。
- `meta::registration_errc::missing_base`：基类未注册。

重复注册同一个类型时，如果 meta 类型信息一致通常返回 `duplicate_id` 或成功保留已有数据；
如果属性名或同名方法的签名重复，会返回 `duplicate_field` / `duplicate_method`；如果同名、同 GUID
或同运行期类型 id 对应的 meta 类型信息不一致，会返回 `inconsistent_type` 或对应的重复错误。

## 线程安全边界

构建器在单线程中收集声明并建立索引。宿主通过锁或其他同步机制移交 `registry_ref`，读者可以并发查询。替换注册代时，仍须保留旧视图借用的所有者。
