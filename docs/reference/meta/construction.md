<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 构造与工厂

## 登记对象工厂

宿主可以为运行期对象登记接收结果资源的工厂。

```cpp
void* construct_player(caors::memory_resource* resource);
void destroy_player(caors::memory_resource* resource, void* value) noexcept;

auto status = builder.type<player>(caors::stable_type_id{player_guid}, "game.player")
    .base<actor>()
    .factory(&construct_player, &destroy_player)
    .commit();
if (status.failed())
  return;
```

`.constructor<>()` 登记可反射调用的无参构造。使用 `.factory(construct, destroy)` 时，`destroy` 必须按 `construct` 的分配方式释放对象。
需要原生值初始化时，调用 `meta::make_any(std::allocator_arg, resource, type)`。反射构造与工厂有各自的登记来源，两者都通过选中的签名调用。

需要按参数创建实例时，可以登记构造签名：

```cpp
struct actor {
  explicit actor(int health) : health(health) {}
  int health = 0;
};

if (builder.type<actor>("game.actor").constructor<int>().commit().failed())
  return;
```

`constructor<Args...>()` 使用 `std::span<const meta::argument>` 参数列表做精确匹配：参数数量必须一致，
参数类型必须和 `Args...` 去 cv/ref 后一致；非 const 左值引用参数要求通过 `caors::arg(ref)`
传入可写引用。
按来源和实参选择签名，再调用该签名。以下函数接收宿主选择的来源，既可用于 `construction_source::constructor`，也可用于 `construction_source::factory`。

```cpp
caors::result<caors::meta::any> instantiate(caors::meta::type type,
                                           caors::meta::construction_source source,
                                           std::span<const caors::meta::argument> args,
                                           caors::memory_resource* resource) {
  const auto signature = type.constructions().match(source, args);
  if (!signature)
    return caors::unexpected{caors::error{caors::meta::registration_errc::invalid_argument}};
  return signature.value().invoke(type, args, resource);
}
```

查询返回 `meta::construction_match_result`。与方法重载一样，用 `kind()` 读取匹配结果。构造按指定来源精确匹配类型与引用权限，唯一命中返回 `match_kind::exact`，无匹配返回 `none`，多个匹配返回 `ambiguous`。仅在成功后调用 `value()` 取得借用句柄。调用前会重新校验目标和实参；冻结注册代要求参数类型来自同一代。只有实际调用才可能消费通过 `move_arg` 指定的右值。工厂返回的错误透传给调用方。

`meta::resolve<T>()` 取得无注册代的原生视图。`registry.resolve<T>()` 优先使用本代记录，未登记时返回绑定到本代的原生视图。按 ID、名称或 GUID 查询只匹配本代已登记的记录。
普通业务类型仍应通过 `builder.type<T>("name")` 显式注册，通过同一构建器登记属性、类型化元数据和能力，再调用 `commit()` 暂存。
