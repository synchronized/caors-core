<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 方法、重载与调用

## 方法注册

`builder.type<T>(name)` 也可以注册成员函数指针：

```cpp
struct actor {
  int health = 100;

  void damage(int amount) { health -= amount; }
  int score() const { return health * 2; }
};

auto status = builder.type<actor>("game.actor")
    .property<&actor::health>("health")
    .method<&actor::damage>("damage")
    .method<&actor::score>("score")
    .commit();
if (status.failed())
  return;
```

使用 `meta::registry_builder` 时，`.method<&actor::damage>("damage")` 返回该声明的代理。
方法选项由 `caors/meta/registration/method_options.h` 提供。可以将选项和类型化注解写在同一对括号中，例如：

```cpp
struct editor_action {};
caors::meta::registry_builder builder;
auto registration = builder.type<actor>(caors::stable_type_id{caors::guid::literal("34395c0b-cb4a-452d-859b-8e7b1fd7c88f")});
auto damage = registration.method<&actor::damage>("damage");
registration.method<&actor::score>("score");
damage(caors::meta::registration::parameter_name("amount"), editor_action{});
auto status = registration.commit();
```

同名重载各自保存注解，通过具体 `method` 的 `metadata().find<T>()` 查询。若 C++ 函数名有重载，
可用 `static_cast<成员函数指针类型>(&T::fn)` 选择具体签名。`parameter_name` 与 `default_argument`
只作用于选中的重载。重复签名、同一重载的重复注解或无效参数选项都会使本次类型提交失败。

当前方法能力的边界：

- 只支持成员函数指针，包括 `const` 成员函数。
- 参数通过 `std::span<const caors::meta::argument>` 传入，类型必须和注册时的方法参数精确匹配。
- `argument::try_cast<const T>()` 读取实参，`try_cast<T>()` 请求可写地址。类型不匹配或权限不足返回 `nullptr`。
  `const argument` 保留原实参的写权限。
- 已有 `any_ref` 需要通过 `caors::arg(ref)` 包装成 `argument`；非 const 左值引用参数要求底层引用可写。
- 右值引用参数需要显式使用 `meta::move_arg(...)`，避免反射调用隐式 move 外部对象。
- 非 const 成员函数只能通过可写对象指针调用；`const` 对象只能调用 `const` 成员函数。
- `invoke()` 返回 `meta::invoke_result`，可以区分调用失败、`void` 成功、拥有值返回和
  `any_ref` 引用返回。`T&` / `const T&` 返回值会保留为引用，调用方必须保证原对象生命周期覆盖引用使用期。
  按值返回的对象由结果独占，支持在最终地址构造不可移动类型。
- 按名同步调用可见成员方法可写 `type.invoke("update", host, dt)`；模块函数可写 `module.invoke("distance", a, b)`。成员调用包含 `caors/meta/method.h`，模块调用包含 `caors/meta/module.h`。两者返回 `invoke_result`，使用精确的位置实参匹配。原生实参按目标注册代借用，已有反射借用保留原注册代和权限。
- 可写右值在选定方法后才允许被消费。只读右值返回参数不匹配。只要传入原生右值或临时拥有值，选中的引用返回方法会在执行前以 `unsupported_return_value` 失败。传入左值或显式借用时，调用方须保证引用结果的来源持续有效。
- 同名成员方法保存为 `meta::overloads`，可以通过 `resolve(args)` 按参数列表匹配唯一重载，也可以直接调用
  `overloads::invoke(...)`。
- 调用校验失败时可查询 `invoke_result::failure_reason()`。启用异常时，原生方法抛出的异常经 `method::invoke` 和重载组的 `invoke` 原样传播。
- 需要区分匹配失败原因时使用 `overloads::match(args, options)`。返回的 `method_match_result`
  可以区分未匹配、精确匹配、转换匹配和歧义匹配；`resolve()` 只返回唯一匹配的方法视图。
- 反射签名用 `parameter` 表示形参，一次调用提供的值用 `argument` 表示实参。例如，登记 `spawn(int count)` 时用 `parameter_name("count")` 命名形参；调用时用 `narg("count", amount)` 把变量 `amount` 作为命名实参传入。
  默认按位置匹配。启用 `argument_match_options::allow_named_arguments` 后，按已登记的形参名重排实参。
- `default_argument(value)` 从最右侧形参开始向左登记默认实参，由方法声明持有。默认要求实参数量与形参数量相同。
  启用 `argument_match_options::allow_default_arguments` 后，位置调用和命名调用均可按方法所属注册代只读借用默认值，补齐省略的实参。
  传入另一代创建的 `any` 后，来源注册表可在登记完成后释放。若该值使用了显式内存资源，资源须活过默认值。
- 自由函数、静态函数、唯一 `operator()` 签名的 lambda 和函数对象不挂到 `meta::type` 上；它们通过
  `builder.module(name).function(...)` 注册为 module 级函数，调用时不需要传入 instance。
- `argument_match_options::conversion_policy` 默认是 `exact_only`。显式设置为 `numeric_safe` 时，
  方法匹配允许安全数值 widening，例如 `int -> long long`、`unsigned int -> unsigned long long`、
  `float -> double`，以及能完整表示来源整数精度的整数到浮点转换；窄化、浮点到整数、
  有符号到无符号、可能丢失取值范围的转换和字符串解析都不会隐式发生。
- 显式设置为 `string_parse` 时，方法匹配允许把 `caors::string`、`caors::string_name` 或
  `std::string_view` 解析为布尔、整数、浮点、`caors::string_name`、`caors::string`、`std::string`、
  `guid` 和枚举值。枚举优先按已注册枚举项名称匹配，未命中时再按底层整数文本解析。
  解析要求完整消费输入。文本格式错误、溢出或非有限浮点值都视为参数不匹配。启用异常时，解析文本和准备匹配所需临时内存产生的分配异常传播给调用方。该策略不包含
  `numeric_safe` 的数值 widening。
- 重载解析先比较所有可用候选的精确匹配与转换匹配，精确匹配优先。对于同级候选，可写左值优先绑定到同类型的可写引用，显式右值优先绑定到右值引用。命名参数按调用方提供的名称比较。
- 调用成员方法时，只读宿主只能调用 const 方法，可写宿主优先非 const 方法。仅提供参数的 `match` 和 `resolve` 没有宿主权限信息。如果两个候选各有优势，或完全同级，则报告歧义。登记顺序不会改变结果。
- `argument_match_options::allow_custom_conversions` 默认关闭。开启后，匹配会查询来源类型注册的
  `meta::cap::argument_conversion` capability；匹配只用 `can_convert(target)` 判断候选。选定方法后，调用对每个需要自定义转换的实参执行一次 `convert`。如果具体值转换失败或结果属于其他注册代，调用返回 `argument_mismatch`，原生方法不会执行。
- 转换产生的临时值由本次调用持有，生命周期覆盖本次 `invoke()` 调用。
  `argument_match_options::scratch_resource` 可显式指定参数补全、重排和内建转换使用的临时资源；
  为空时使用当前线程临时资源。传入 `caors::arena_resource` 时，调用入口会建立嵌套作用域，并在临时对象
  完成析构后统一回滚；返回的 `invoke_result` 不引用该临时资源。
- 暂不支持泛型/重载 lambda 自动签名选择。

```cpp
struct actor {
  int add(int left, int right) { return left + right; }
};

auto status = builder.type<actor>("game.actor")
    .method<&actor::add>("add")(caors::meta::registration::parameter_name("left"),
            caors::meta::registration::parameter_name("right"),
            caors::meta::registration::default_argument(8))
    .commit();
if (status.failed())
  return;

auto registry = builder.build().value();
actor instance{};
int left = 5;
std::array<caors::meta::named_argument, 1> args{
    caors::meta::narg("left", caors::meta::make_any_ref(registry.resolve<int>(), left)),
};

caors::meta::argument_match_options options{};
options.allow_default_arguments = true;
options.allow_named_arguments = true;
options.conversion_policy = caors::meta::argument_conversion_policy::numeric_safe;

auto reflected = registry.resolve<actor>();
auto result = reflected.find_overloads("add")
                  .invoke(caors::meta::make_any_ref(reflected, instance), args, options);
```

`meta::method` 当前提供：

- `valid()`：判断视图是否仍有效。
- `name()`：查询方法名。
- `get_return_type()`：查询返回值类型；`void` 返回值返回无效 `meta::type`。
- `return_kind()` 区分声明的 `void_value`、`value`、`reference` 和 `const_reference`。无效方法返回 `failed`。
- `parameters()` 以只读范围返回声明顺序上的参数，与 `construction::parameters()` 使用相同的描述类型。每项的 `native` 是原生类型 ID，`mode` 是传递方式。无效或无参方法返回空范围。
- `parameter_count()` 返回参数个数。`get_parameter_type(i)` 在方法所属注册表中解析第 `i` 个参数的类型，越界返回 `std::nullopt`。
- `get_parameter_name()`：查询已注册参数名；未注册参数名或下标越界返回空名称。
- `default_argument_count()`：查询已注册的尾部默认参数数量。
- `const_method()`：判断是否是 `const` 成员函数。
- 脚本导出和编辑器命令通过 `metadata().find<T>()` 查询各自的方法注解。
- `matches_arguments(args, options)`：按参数列表检查该具体方法是否可调用。
- `invoke(instance, args, options)`：在实例上调用成员方法，并返回 `meta::invoke_result`。
- `invoke(args, options)`：调用全局函数，并返回 `meta::invoke_result`。
- `try_invoke<T>()`：调用方法并按指定类型读取返回值。
- `args` 使用 `span<const meta::argument>`；已有 `any_ref` 需要先通过 `caors::arg(ref)` 包装成参数。
- 命名调用使用 `span<const meta::named_argument>`，并且必须显式开启
  `argument_match_options::allow_named_arguments`。

`meta::invoke_result` 当前提供：

- `succeeded()` / `operator bool()`：判断调用是否成功。`void` 成功也会返回 true。
- `kind()`：返回 `failed`、`void_value`、`value`、`reference` 或 `const_reference`。
- `failure_reason()`：调用失败时返回 `invalid_method`、`invalid_object`、`const_violation`、
  `argument_mismatch`、`ambiguous_overload`、`invocation_failed` 或
  `unsupported_return_value`；成功结果返回 `none`。`unsupported_return_value` 用于拒绝可能引用本次调用临时值的返回；原生方法尚未执行。
- `value()`：按结果对象的只读性返回拥有值的可写或只读引用。
- `ref()` 读取可写引用返回，`const_ref()` 只读访问两种引用返回。
- `try_cast<const T>()` 读取拥有值或任一种引用。可写结果上的 `try_cast<T>()` 请求可写地址，
  若方法返回 `const T&` 则返回 `nullptr`。`const invoke_result` 只提供只读指针。
  访问拥有值时须保留结果对象，访问引用时须保持原对象存活。

`meta::overloads` 当前提供：

- `valid()`：判断同名方法集合是否有效。
- `name()`：查询方法名。
- 可直接用 `for (auto method : type.find_overloads("move"))` 按登记顺序遍历，也可用 `methods()` 获取重载范围。
- `size()`、`empty()` 查询候选数量和空状态。`at(i)` 越界时返回无效方法。未命中的重载组为空。
- 直接遍历重载组的迭代器可独立于组句柄使用，须保持注册代和原生模块存活。使用 `methods()` 返回的范围时，须同时保持该范围存活。
- `single()`：只有一个重载时返回该 `meta::method`；存在多个重载时返回无效视图。
  调用方要求名称唯一时可用 `type.find_overloads("update").single()`。需要按实参选择时使用重载组的 `match(args)` 或 `invoke(host, args)`。
  `at(0)` 只表示登记顺序中的第一项，不参与参数匹配或歧义检查。
- `match(args, options)`：返回结构化 `meta::method_match_result`，区分未匹配、精确匹配、转换匹配和歧义匹配。
- `resolve(args, options)`：按参数列表匹配唯一重载；没有匹配或匹配不唯一时返回无效视图。开启默认参数或
  命名参数后，如果多个重载都能匹配，也会返回无效视图。
- `invoke(instance, args, options)`：先解析唯一成员方法重载，再调用具体方法，并保留完整调用结果语义。
- `invoke(args, options)`：调用全局函数重载，并保留完整调用结果语义。
