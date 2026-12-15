<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 类型注册与初始化

## 公共 API

使用 `find_package(caors CONFIG REQUIRED COMPONENTS meta)`，链接 `caors::meta`，包含 `<caors/meta/registry_builder.h>`。宿主创建一个 `registry_builder`，各模块向它提交声明。一次成功的 `build()` 生成一个只读注册代。

| 入口 | 名称 | 持久身份 |
| --- | --- | --- |
| `builder.type<T>()` | 默认 | 读取声明 |
| `builder.type<T>("Player")` | 指定 | 读取声明 |
| `builder.type<T>(id)` | 默认 | 校验宿主输入 |
| `builder.type<T>(id, "Player")` | 指定 | 校验宿主输入 |

默认名依次采用声明名、组合名和编译器拼写。显式名称不能为空，也不能与声明名冲突。编译器拼写可能随工具链变化。

持久身份由 `caors::type_declaration_traits<T>::value.stable_id` 声明，读取方式见[类型定制点](../reference/traits.md)。宿主传入的 `caors::stable_type_id` 为 nil 时沿用声明，两者都为空时只创建运行期记录。两者均非空且不同则返回 `inconsistent_type`。不同类型使用相同的非空身份会返回 `duplicate_guid`。宿主输入只影响本代。

## 显式初始化

```cpp
#include <caors/meta/registry_builder.h>

struct Player {
  int health = 100;
  void heal(int amount) { health += amount; }
};

caors::error register_game(caors::meta::registry_builder& builder) {
  return builder.type<Player>("Player")
      .property<&Player::health>("health")
      .method<&Player::heal>("heal")
      .commit();
}
```

成员指针在编译期绑定，登记名称仍可在运行期提供。构造签名用 `.constructor<Args...>()`，配对的分配与销毁用 `.factory(construct, destroy)`。

## 构建和移交注册代

```cpp
caors::meta::registry_builder builder;
auto status = register_game(builder);
if (status.failed()) return status;
auto result = builder.build();
if (!result) {
  // 在这里记录 result.error() 中的冲突位置并处理失败。
  return result.error().cause;
}
auto generation = std::move(result).value();
auto player = generation.resolve<Player>();
auto health = player.find_property("health");
// 宿主持有 generation，直到所有借用它的视图都不再使用。
```

请先保存构建结果或取出的 `registry_ref`。临时 `registry_ref` 不能直接调用 `resolve`、`find_module`
或 `types`。例如 `builder.build().value().resolve<Player>()` 会在编译时被拒绝。
也不要从临时结果用 `builder.build()->resolve<Player>()` 保存视图，指针访问无法检查所有者的寿命。
模块、成员及枚举出的类型视图均借用注册代，提供原生描述的插件也须保持加载。

`generation.resolve<T>()` 在本代没有登记时回退到原生描述。`generation.resolve(type_id_of<T>())` 只查询登记记录。需要通过显式实参数组调用方法时，用 `caors::arg(caors::meta::make_any_ref(generation.resolve<int>(), amount))` 创建同代借用。直接调用可传原生参数，由调用入口绑定到目标代。

## 初始化和校验

普通类型和枚举可放进同一批次。以下代码演示另一种登记方式。

```cpp
enum class State { idle, running };

caors::error register_batch(caors::meta::registry_builder& builder) {
  auto batch = builder.batch();
  batch.type<Player>("Player").property<&Player::health>("health");
  auto& states = batch.type<State>("State");
  states.value("idle", State::idle);
  states.value("running", State::running);
  if (auto error = batch.validate_all(); error.failed()) return error;
  return batch.commit();
}
```

单个草稿用 `validate()` 预检。批次的 `validate_all()` 检查剩余声明与已登记项之间、剩余声明彼此之间的
运行期 ID、名称和非空持久身份冲突，不提交记录。跨类型依赖仍由 `build()` 检查。

批次按顺序提交，首个登记错误会终止本批，之前成功的项仍然保留。用 `batch.diagnostic()` 查询失败项。
启用异常时，若提交抛出 `std::bad_alloc`，可在恢复资源后再次调用 `batch.commit()`，从中断项继续。
成功后追加的声明需要再次提交。重复提交不会重放已成功的项。

扩展由 `builder.extend<T>()` 提交，可以先于类型声明。

## 注册失败处理

`commit()` 只将声明暂存到构建器。类型之间的依赖在 `build()` 时校验。例如 `.base<Actor>()` 缺少对应声明时会得到 `missing_parent`，可补交 `Actor` 再次构建。无法修复的声明冲突应换新构建器。失败的候选不会改变已经发布的注册代。

## 内部实现边界

构建器仅供单线程写入。宿主通过同步机制移交 `registry_ref`，读者可并发访问该代。切换注册代时，旧视图仍借用旧代。自定义资源必须覆盖注册代和所有草稿的生命周期。插件提供的代码和数据也须保持加载。

## 从旧版迁移

- 将 `.property("health", &Player::health)` 改为 `.property<&Player::health>("health")`，省略原先可选的属性类型名。属性类型由成员指针推导。
- 只读属性用 `.property<&Player::get_health>("health")`，只写属性用 `.property<nullptr, &Player::set_health>("health")`。省略的一侧使用 `nullptr`，带具体指针类型的空值会被编译器拒绝。
- 将 `.method("heal", &Player::heal, annotation)` 改为 `.method<&Player::heal>("heal")(annotation)`。重载函数用 `static_cast` 指定签名。
- 只读属性改用 `.property<&Player::get_health>("health")`，读写属性用 `.property<&Player::get_health, &Player::set_health>("health")`。运行期选择成员时，可在分支中分别调用已绑定的登记代码。模块级全局变量、函数及捕获 lambda 的登记方式不变。
- 自定义类型的名称和持久身份统一声明在 `caors::type_declaration_traits<T>::value`。包含 `caors/identity/type_declaration.h`，数学类型的声明由 `caors/integration/math_type_declaration.h` 提供。
- 迁移按名称查找的代码时也要检查组合名，例如 `std.vector<i32>`。对照[规范标量表](../reference/traits.md#规范标量名称与持久身份)检查已有标量 GUID。若存档将旧自定义 GUID 用作类型标签，读取时需要由应用按已知类型显式映射，不能按字节宽度猜测身份。
- 将模块登记函数的参数改为 `registry_builder&`，类型和枚举统一使用 `builder.type<T>(name)`。批次改用 `builder.batch()`，基类改用 `.base<Base>()`。
- 将原始类型 GUID 在输入边界显式包装为 `caors::stable_type_id{guid}`。将 `stable_type<T>` 改为 `type<T>`，空身份直接省略。读取使用 `type.stable_id()`。实例 GUID 保持原类型。
- 序列化诊断中的 `plan_error::type_guid` 已改为 `plan_error::stable_id`，字段类型由 `caors::guid` 改为 `caors::stable_type_id`。用 `issue.stable_id` 查询注册代。对接仍接收原始 GUID 的接口时，传入 `issue.stable_id.value()`。
- 将直接构造和冻结注册表改为 `builder.build()`，保留返回的所有者。不要混用新旧布局的宿主、插件或静态库。存档中的 GUID 编码保持不变。
