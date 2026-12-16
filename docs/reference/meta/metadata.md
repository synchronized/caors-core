<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 类型、成员与枚举注解

## metadata

类型、属性、方法和枚举项通过 `metadata()` 返回只读的 `meta::metadata_set`。使用
`type.metadata().find<M>()`、`property.metadata().find<M>()` 或 `entry->metadata().find<M>()` 查询原生注解。
缺少注解时返回空指针，查到的指针借用所属注册代。

使用 `registry_builder` 时，`.metadata(M{...})` 将注解登记到类型。属性、方法、构造函数、工厂和枚举项都支持两种注解写法。
直接传一条或多条注解会返回草稿引用，例如 `.method<&T::run>("run", A{}, B{})`。
省略注解会返回该声明的代理，可用 `.method<&T::run>("run")(A{}, B{})` 得到相同结果。
对于构造函数和工厂，对应的直接写法是 `.constructor<int>(A{}, B{})` 和 `.factory<&make>(A{}, B{})`。
枚举项可用 `.value("idle", State::idle, A{}, B{})`。

代理按声明下标定位，追加其他声明后仍可给先前的声明添加注解。单独保存代理时，
须保留所属草稿，在移动草稿或成功提交前使用代理。草稿支持移动构造，禁止移动赋值。
同一目标重复登记同一归一化类型会使整个类型提交返回 `registration_errc::duplicate_component`。
类型构建器的 `.emplace_metadata<M>(args...)` 可直接构造不可移动的注解。

`builder.type<T>(id)` 返回的候选只在 `commit()` 成功时被消耗。提交期间若抛出
`std::bad_alloc`，已有声明和属性、枚举项等代理仍然有效，可在原候选上继续添加声明并重新提交。
若名称或 GUID 与已登记类型冲突，应更正名称或 GUID 并创建新的候选。

多个模块可以向同一个 `registry_builder` 提交独立扩展。例如，序列化模块先提供 Codec，
游戏模块随后提供稳定身份和属性，两次提交也可以交换顺序。

```cpp
auto codec = caors::serialization::cap::codec::of<player, player_codec>();
if (auto status = builder.extend<player>().capability(std::move(codec)).commit(); status.failed())
  return status;
return builder.type<player>(caors::stable_type_id{player_guid}).property<&player::health>("health").commit();
```

`extend<T>().metadata(M{...})` 添加类型注解，`.property("health", M{...})` 给 T 直接声明的属性添加注解。
仅扩展类型注解或能力时，也可以由扩展创建原生类型的注册记录。跨提交的冲突在 `build()` 时报告，
`.error()` 给出错误码 `cause`、目标类型、属性名和发生冲突的注解或协议 ID。
`extension` 是本次扩展按提交顺序的零基下标，`previous_extension` 指出已有键来自哪次扩展；
键来自正式声明时后者为空。缺少属性声明时可补交类型后重试，重复键需要在新的构建器中更正。

`.constructor<Args...>()(M{...})` 和 `.factory<&fn>()(M{...})` 将注解登记到具体构造签名或工厂。
`type.constructions()` 返回借用范围，按登记顺序从记录生成签名句柄。可用 `auto ctor = type.constructions().front();` 按值保存已登记的构造入口；句柄只占一个指针，注解由注册表持有。调用方须保证原注册代和原生模块有效；传入另一代的同类型会返回 `invalid_argument`。每项可用 `source()`、`parameters()` 和
`metadata().find<M>()` 查询。不同签名可各自登记同类型注解。相同参数类型和传递方式的构造函数、
同一个工厂或同一签名上的重复注解会使整份类型提交失败。调用签名时须持有并传入其所属注册代。

固定含义的注解由使用它的模块声明。以下分类和显示名都保存文本，查询时由类型区分。
对同一个目标重复登记 `category` 会得到 `duplicate_component`。有动态键需求的模块可以把自己的字典作为一条注解登记。

```cpp
struct category { caors::string text; };
struct display_name { caors::string text; };
struct scriptable {};

auto declaration = builder.type<actor>(caors::stable_type_id{actor_guid});
declaration.metadata(category{"gameplay"})
    .property<&actor::health>("health")(display_name{"Health"})
    .method<&actor::damage>("damage")(scriptable{});
if (declaration.commit().failed())
  return;
auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
const auto* group = registry.resolve<actor>().metadata().find<category>();
```

## 枚举项的类型化 metadata

`builder.type<T>(name)` 支持在 `.value(name, value)` 后用括号登记注解。
同值别名可以分别携带注解。以下示例仅隐藏别名 `on`。

```cpp
enum class actor_state { idle, running };
struct editor_hidden {};
caors::meta::registry_builder builder;
auto declaration = builder.type<actor_state>(caors::stable_type_id{caors::guid::literal("1ec31218-de42-4723-ab91-dcbe1748afb3")});
declaration.value("idle", actor_state::idle)
    .value("running", actor_state::running)
    .value("on", actor_state::running)(editor_hidden{});
if (declaration.commit().failed())
  return;
auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
auto state_type = registry.resolve<actor_state>();
auto values = state_type.capability<caors::meta::cap::enumeration>();
if (const auto* entry = values.find("on")) {
  bool hidden = entry->metadata().find<editor_hidden>() != nullptr;
}
```

`entries()` 按登记顺序遍历。`find(name)` 定位具体名称，`find(number)` 返回首个同值登记项。
`underlying_type()` 和 `is_signed()` 可查询底层类型和符号。

`caors/meta/metadata_set.h` 提供 `meta::metadata_set`。每项按去掉 cv/ref 的原生类型 ID 保存一份载荷；
同一项重复登记同类型会返回 `registration_errc::duplicate_component`。装配绑定时可用
`metadata().emplace<T>(args...)` 原位构造不可移动的注解。冻结后的查询返回只读借用，使用期间须持有有效注册代。

```cpp
namespace cap = caors::meta::cap;
actor_state state = actor_state::running;
auto view = caors::meta::make_any_ref(state_type, state).capability<cap::enumeration, cap::access::read_write>();
if (view) {
  auto number = view->read();
  auto facade = state_type.capability<cap::enumeration>();
  if (const auto* idle = facade.find("idle"); idle && !view->write(idle->value))
    return;
}
```

`read()` 保留底层符号并允许未命名值。`write()` 检查符号和底层范围，非作用域枚举还要求数值已登记。
反射属性和方法参数按名称解析时都接受同值别名。手工提供的绑定须声明 `data.underlying_type` 和与规范数值一致的 `data.is_signed`，使用 `model` 时由模型填充。

类型名称与 GUID 表达类型身份。注解的使用方定义其语义，例如配置校验器读取属性约束，序列化 Plan 读取记录和字段策略。

## 类型扩展数据

类型级模块数据统一走：

- capability：需要通过 `meta::type` 或 `meta::any_ref` 查询并提供行为时使用，可注册 owned data；
- metadata：只表达工具、编辑器提示、配置标签等轻量只读信息时使用；
- 模块自己的索引：需要批量扫描、热重载替换或复杂生命周期时由上层模块管理。

这样可以避免 type extension 与 capability data 重复表达“给类型挂一份动态数据”。模块间的服务发现由宿主协议管理。

映射和集合 通过绑定后的视图同步访问元素。支持迭代的绑定也可以直接使用范围 for。自定义适配和借用规则见[属性与方法参考](README.md)。
