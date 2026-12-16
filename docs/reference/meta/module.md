<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 模块全局属性与函数

## meta::module

模块属于单个注册代。同名模块在构建期间可追加属性和函数；冻结后，模块视图借用该代，旧构建器不能继续写入。
类的 `static` 成员变量和 `static` 成员函数也按同一套 global 入口注册到 module 上；它们不属于某个
`meta::type` 的成员属性或成员方法，调用时不需要传入 instance。

module 的公开注册 API 只保留 `property()` 和 `function()`。底层 `module_record`、`property_record` 和
`method_record` 是内部存储结构，不作为普通扩展入口使用。

```cpp
int version = 1;

int add(int left, int right) {
  return left + right;
}

// 以下代码放在函数内，按值捕获局部变量。
int offset = 10;

caors::meta::registry_builder builder;
auto module = builder.module("game");
module.property("version", &version)
    .function("add", &add)
    .function("add_offset", [offset](int value) { return value + offset; });
if (!module.succeeded())
  return;

auto built = builder.build();
if (!built)
  return;
const auto& registry = built.value();
caors::meta::module game = registry.find_module("game");
caors::meta::property version_property = game.find_property("version");
caors::meta::overloads add_function = game.find_overloads("add");

if (!version_property.try_set_any(caors::meta::make_any<int>(2)))
  return;

int left = 1;
int right = 2;
std::array<caors::argument, 2> args{
    caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), left)),
    caors::arg(caors::meta::make_any_ref(registry.resolve<int>(), right)),
};
caors::meta::invoke_result sum = add_function.invoke(args);
```

module 和 class 的边界：

- `builder.type<T>(name)`：注册 C++ 类型、成员属性、成员方法、父类型、factory 和类型级 capability。
- `builder.module(name)`：注册全局/静态属性和全局/静态函数，查询时通过 module 名称进入。
- `builder.module(name).function(name, callable)` 支持函数指针、静态成员函数指针、唯一
  `operator()` 签名的 lambda 和函数对象。带捕获 lambda 会由 module method 持有；泛型 lambda
  或重载 `operator()` 的函数对象需要先包装成唯一签名。
- module 上的 `property::get_any()`、`property::get_any()`、`property::get_ref()`、`property::try_set_any()`
  和 `property::try_set_any()` 不接收对象地址。
- module 上的 `method::invoke(args)` 和 `overloads::invoke(args)` 不接收对象地址；成员方法使用
  `invoke(object, args)`。
- 调用结果统一使用 `meta::invoke_result` 表达，可以区分调用失败、`void` 成功、拥有值返回和引用返回。
