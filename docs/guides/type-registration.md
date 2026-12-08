<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 类型注册与初始化

本文档说明 CAORS 当前推荐的类型注册顺序和初始化策略。这里的注册只面向 C++ 类型；脚本或动态类型后续应使用独立注册系统，再通过上层 resolver 和 C++ 运行期数据交互。

## 公共 API

纯反射工具在 CMake 中使用 `find_package(caors CONFIG REQUIRED COMPONENTS meta)`，并将目标链接到 `caors::meta`。值路径、身份序列和标量转换可直接复用 Data，无需查找 GLM。

包含 `caors/meta/registration.h` 可使用类型、枚举和批量注册入口。只需要其中一项时，可直接包含 `caors/meta/registration/` 下的对应头文件。

`caors::meta::registration::type_<T>(registry, name)` 将类型名、反射属性、方法和类型化元数据收集到同一条注册链路。
对象类型也使用这个入口。若宿主需要按运行期类型调用默认构造，在注册链上使用 `.constructor<>()`。需要配对管理分配与销毁时使用 `.factory(construct, destroy)`。

当前公共注册入口如下：

| 入口 | 用途 |
| --- | --- |
| `meta::registration::type_<T>(registry, name)` | 使用指定名称注册普通 C++ 类型，并收集反射信息、类型化元数据和显式能力。 |
| `meta::registration::type_<T>(registry)` | 使用 `identity::declared_type_name<T>()` 提供的名称进行普通注册。 |
| `meta::registration::enum_<T>(registry, name)` | 注册枚举类型和枚举项。 |
| `meta::registration::value(name, value)` | 枚举项批量注册输入，用在 `meta::registration::enum_<T>(registry, name)(...)`。 |
| `meta::registration::batch(registry)` | 顺序收集多个 type/enum builder，并在 `commit()` 时批量提交。 |
| `registry.add_registration(fn)` | 可选的延迟注册函数收集入口，最终仍应调用统一 registration builder。 |

type/enum builder 提供 `validate()` 预检入口。它会执行结构校验、registry 冲突检查和可提前检查的模块数据校验，
但不会发布类型记录。`validate()` 成功后同一个 builder 仍可继续 `commit()`；失败后 builder 保留失败状态。

普通类型示例：

```cpp
void register_actor(caors::meta::registry& registry) {
  caors::meta::registration::type_<actor>(registry, "game.actor")
      .property("id", &actor::id, caors::serialization::field{})
      .method("rename", &actor::rename)
      .metadata(caors::serialization::record{})
      .commit();
}
```

枚举类型示例：

```cpp
enum class actor_state {
  idle,
  running,
  hidden,
};

void register_actor_state(caors::meta::registry& registry) {
  caors::meta::registration::enum_<actor_state>(registry, "game.actor_state")
      (caors::meta::registration::value("idle", actor_state::idle),
       caors::meta::registration::value("running", actor_state::running))
      .value("hidden", actor_state::hidden)
      .commit();
}
```

批量注册示例：

```cpp
caors::error register_game_types(caors::meta::registry& registry) {
  caors::meta::registration::batch_builder batch = caors::meta::registration::batch(registry);

  batch.type_<actor>("game.actor")
      .property("id", &actor::id, caors::serialization::field{})
      .metadata(caors::serialization::record{});

  batch.enum_<actor_state>("game.actor_state")
      (caors::meta::registration::value("idle", actor_state::idle),
       caors::meta::registration::value("running", actor_state::running));

  return batch.commit();
}
```

## 内部实现边界

当前聚合入口使用 registry pending model：builder 在注册阶段收集 meta 属性/方法、序列化 schema、
显式工厂和其他类型能力，`commit()` 时一次性发布完整 `type_data`。发布后的
`type_data` 不会再通过 `meta::registration::type_<T>(registry, name)` 或 `meta::registration::enum_<T>(registry, name)` 修改；重复提交
同一个类型会返回 `meta::registration_errc::duplicate_id`，并保留已有注册数据。

局部上下文的注册与查询见[上下文测试](../../tests/meta/registry/context_test.cpp)。持久化类型通过 `metadata(serialization::record{})` 授权显式字段，并把 `serialization::field` 附在对应的属性声明上。需要包含全部本地实例属性时，显式指定 `record_policy::all`。`registry.init()` 仍负责执行
延迟注册函数并校验注册表。

枚举注册统一使用 `meta::registration::enum_<T>(registry, name)`。枚举项、枚举项 metadata、类型 GUID、类型 metadata
和 capability 都在 builder pending 阶段收集；只有 `.commit()` 成功后，`registry.find_type<T>()` 才能查到该枚举类型。
如果枚举项名称重复或类型名为空，builder 会保存错误状态，`commit()` 不会发布半成品类型。

Registry 在冻结前追加类型，重复类型、名称或 GUID 会报告错误。宿主将候选 Registry 显式传给模块。各模块成功注册并通过冻结校验后，宿主才切换环境。借用视图的使用者须持有对应代的所有者。

批量注册第一版不提供事务回滚。`meta::registration::batch_builder::commit()` 会按追加顺序提交每个 builder，
遇到第一个错误立即停止并通过 `diagnostic()` 返回失败项的 index、kind、type id、name 和 error。已经成功提交的
前置项会保留在 registry 中，失败项之后的注册项不会提交。批量注册也不提供隐式 replace；重复类型、重复名称或
重复 GUID 仍按普通 builder 规则返回错误。

`meta::registration::batch_builder::validate_all()` 会预检每个 item 的结构、registry 冲突以及同一 batch 内显式
ID/name 重复；它不发布任何记录。它不是完整事务提交：如果其他线程或模块在 `validate_all()` 和
`commit()` 之间修改同一个 registry，`commit()` 仍可能失败。

批量注册错误处理示例：

```cpp
caors::meta::registration::batch_builder batch = caors::meta::registration::batch(registry);
batch.type_<actor>("game.actor");
batch.enum_<actor_state>("game.actor_state")
    .value("idle", actor_state::idle)
    .value("idle", actor_state::running);

caors::error status = batch.commit();
if (status) {
  caors::containers::string message = batch.diagnostic_message();
  const caors::meta::registration::batch_diagnostic* diagnostic = batch.diagnostic();
  // diagnostic->kind / index / id / name / status 可用于日志、断言或工具链展示。
}
```

`diagnostic_message()` 返回类似
`registration batch failed at item 1: enum game.actor_state duplicate name` 的可读文本。
需要结构化处理时优先读取 `diagnostic()`；只需要日志时使用 `diagnostic_message()`。

## 构建和移交注册代

用 `registry_builder::type<T>()` 创建候选并显式 `commit()`。主构建器可以移动，未提交候选仍指向同一代。成员注解代理借用具体候选，在候选移动或销毁前使用。

`build()` 成功时交出 `registry_ref` 并结束本次构建。重复发布、在已结束的构建器上提交，以及主构建器销毁后通过旧候选提交，都返回 `registration_errc::invalid_argument`。冻结失败时构建器继续持有该代，修复原因后可重试。通过 `registry_options::internal_resource` 指定的资源须覆盖候选及已发布注册代的寿命。

宿主需要更换注册结果时，独立构建下一代，并在同步点切换。模块的注册和关闭顺序见[动态模块接入](plugin-integration.md)。

`validate()` / `validate_all()` 是当前的 dry-run 形式。它们只保证调用时刻的结构和冲突检查成立，
不提供跨线程事务隔离；真正的全事务提交仍需要独立的候选 Registry 作为边界。

字段声明类型不要求全部完成 `meta::registration::type_<T>(registry, "name")` 注册。属性保留声明的原生类型；标量、容器、optional、tuple 和 variant 由各自的能力描述，指针字段的持久化须显式选择策略。只有需要稳定名称、
GUID、对象工厂、meta 根类型、多态身份或按名称查询的业务类型，才应显式注册到 meta。
字段注册不会为字段类型隐式创建 meta 类型，序列化 codec 注册也不会隐式创建 meta 类型。

nested 类型关系只记录 owner 内部使用的短名和目标 `type_id`。目标类型必须先通过
`meta::registration::type_<Nested>(registry, name)` 或 `meta::registration::enum_<Nested>(registry, name)` 独立注册；owner 再通过
`.nested<Nested>("short_name")` 或 `.nested("short_name", nested_type)` 记录关系。
注册后用 `owner.find_nested("short_name")` 按短名查询，或用 `for (auto [name, target] : owner.nested_types())` 遍历本地声明。

公共 API、registry 和 capability 的边界如下：

- `meta::type` 是统一类型视图。`meta::resolve<T>()` 可返回未注册 C++ 类型视图，`registry.find_type<T>()`
  只返回已注册类型。
- registry 只保存显式注册后的稳定元数据和模块数据，例如名称、GUID、父类型、nested 关系、factory、
  字段、方法和序列化 Schema 元数据。
- CAORS 规范适配提供固有能力。领域模块使用 `registry_builder` 为目标类型登记 `cap::binding<C>`。序列化 Codec 同样通过注册代显式登记。
- `type.capability<C>()` 优先选择本代的完整绑定，再查找类型的固有绑定。

## 显式初始化

最可控的方式是在应用启动阶段显式调用注册函数：

```cpp
int main() {
  caors::meta::registry registry;
  register_core_types(registry);
  register_game_types(registry);
  registry.init();
  run_app();
}
```

这种方式适合游戏、工具和测试程序：注册顺序清楚，错误可以直接返回或记录，也不依赖静态初始化顺序。

## 延迟注册函数

注册函数接收执行它的注册表。宿主在启动期将函数加入指定实例：

```cpp
caors::error register_actor(caors::meta::registry& registry) {
  return caors::meta::registration::type_<actor>(registry, "game.actor").commit();
}

caors::error initialize(caors::meta::registry& registry) {
  if (auto status = registry.add_registration(register_actor))
    return status;
  return registry.init();
}
```

## 初始化和校验

`registry.init()` 的语义是：

- 执行已收集的延迟注册函数。
- 校验 meta 层基础索引和父类型关系。
- 不冻结注册表，也不阻止后续注册。

`registry.freeze()` 执行尚未运行的延迟注册函数，校验并冻结当前 Registry。后续写入返回 `meta::registration_errc::frozen`。

`registry.validate()` 只做一致性校验，不执行延迟注册函数。

宿主在启动或测试初始化时显式传入候选 Registry。所有模块注册完成后冻结，主循环只读查询。冻结前的单次操作由注册表同步，整次环境切换由宿主同步。

## 注册失败处理

注册 API 返回 `caors::error`：

- `meta::registration_errc::duplicate_id`：同一个运行期类型 id 已经注册。测试和初始化代码可按需视为成功。
- `meta::registration_errc::duplicate_name` / `meta::registration_errc::duplicate_guid`：名称或稳定 GUID 冲突，应修正类型声明。
- `meta::registration_errc::missing_type`：nested 类型或其它被引用类型尚未注册。
- `meta::registration_errc::missing_parent`：父类型尚未注册。
- `meta::registration_errc::invalid_field`：meta 属性描述无效、属性名冲突，或属性类型无法生成有效 `meta::type` 能力。

公共业务代码使用 `meta::registration::type_<T>(registry, name)` 完成跨模块注册。用户代码不应直接调用各模块的
`detail` 命名空间函数。属性和方法直接通过 meta 注册能力写入，不再保留独立 reflection 注册入口；
serialization 和 object 的注册能力也收敛到统一 registration builder。
