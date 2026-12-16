<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Meta 值与运行期视图

反射通过 `any` 持有原生 C++ 对象，通过 `any_ref` 和 `const_any_ref` 借用对象。属性与容器中的位置由 `value_ref` 表达。序列化数据树使用 Core 的 `caors::value`。

## 定位与修改冻结注册代中的值

通过 `property.bind(host)` 取得本代实例属性的位置。只读宿主得到 `const_value_ref`，可写宿主得到 `value_ref`，实际读写权限由属性决定。属性可以声明在宿主的基类上；跨注册代或宿主类型不匹配时返回空位置。位置借用宿主和注册表。

在新 Builder 上，`.property<&T::get, &T::set>("field")(meta::allow_mutable_borrow{})` 允许从可写宿主借用 getter 返回的可写左值引用。按值或只读引用 getter 使用该选项会导致提交失败。即使允许直接借用，`set()` 也调用正式 setter，拒绝时返回失败。冻结时，派生类型与基类的同名属性会产生带字段名的诊断。

通过已绑定序列视图的 `sequence.at(index)` 可保存宿主和位置下标。容器扩容后，
下一次读写会重新定位元素。在该下标之前插入项会改变位置指向的元素；越界期间位置暂不可用，
长度恢复后可再次访问。先前取得的原生借用仍遵循容器的迭代器失效规则。
只读自定义模型可以用 `const_value_ref::locate` 接入读取和借用操作。

通过 `caors/meta/value/value_ref.h` 使用 `meta::value_ref`。直接位置借用原生对象，
属性位置保存已绑定的属性及宿主引用。调用方须保持对象及其注册代有效。可用性、可读性、
可写性及借用能力可以分别查询；查询属性能力不会执行 getter。

`set(any&&)` 在成功安装后清空候选。预检失败保留候选，原生操作失败可能已修改候选内容。
`modify(edit)` 优先把真实可写借用传给同步回调，缺少可写借用时使用独立候选。
`modify_copy(edit)` 总是读出独立候选，回调返回成功才写回。回调返回 `result<void>`，
不得保存传入的借用。通过 `std::move(position).as_const()` 可转移为只读位置。

<a id="当前-any-的复制限制"></a>

## 拥有原生对象

包含 `caors/meta/value/any.h` 后，用 `meta::make_any<T>(args...)` 在拥有值的最终存储中构造 `T`。可以直接传不可移动类型的构造参数，也可以传已有对象的左值来复制它。已有的 `any` 只可移动，显式复制用 `clone(resource)`；源类型不可复制或所属注册代失效时返回空值。

只有运行期类型时，用 `meta::make_any(type)` 对该类型做原生值初始化，结果保留传入的注册代。类型无效或不支持原生值初始化时返回空值。调用登记的构造器或工厂需要选择对应签名，见[构造与工厂](meta.md#构造与工厂)。要保存类型描述符本身，可用 `meta::make_any<meta::type>(type)`。

指定存储资源时写作 `meta::make_any<T>(std::allocator_arg, resource, args...)` 或 `meta::make_any(std::allocator_arg, resource, type)`，资源须活过拥有值。直接传给 `make_any<T>` 的普通指针是 `T` 的构造实参。通过 `borrow()` 读写对象，移动拥有者前结束借用。复制已有具名对象并保留注册代可用 `make_any_ref(type, object).to_any()`。

```cpp
auto owned = caors::meta::make_any<int>(7);
auto copy = owned.clone();
auto position = owned.borrow();
position.try_set(9);
```

方法的实参视图借用调用方的对象。`move_arg(source)` 授予原生调用移动权限，调用方须保活 `source`。返回值的读取及显式转换规则见[属性与方法](meta-properties-and-methods.md)。

## any_ref

`meta::make_any_ref(object)` 从原生左值创建借用。可写对象得到 `any_ref`，const 对象得到 `const_any_ref`；`make_any_ref(type, object)` 指定所属注册代。对象和注册代须活过借用。可写句柄用 `as_const()` 降低权限。精确访问使用 `try_cast<T>()`，只读句柄只返回 const 指针。即使句柄本身声明为 `const any_ref`，它的 `data()` 仍返回 `void*`；`const_any_ref::data()` 返回 `const void*`。

拥有者为可写左值时，`borrow()` 返回 `any_ref`；const 左值的 `borrow()` 和任意左值的 `borrow_const()` 返回 `const_any_ref`。直接访问原生对象用 `owner.try_cast<T>()`，类型不匹配返回空指针。只读访问可写拥有者时用 `owner.try_cast<const T>()`。用 `owner.data()` 获取原生地址时，可写左值返回 `void*`，const 左值返回 `const void*`。先把临时拥有值保存为局部变量，再借用或取地址；拥有者移动、重置或销毁会使这些借用失效。

`property.bind(host)` 根据宿主权限返回 `value_ref` 或 `const_value_ref`，用 `borrowable_const()` 和 `borrowable()` 分别查询位置的只读与可写借用权限。`try_borrow_const()` 返回 `const_any_ref`，可写位置上的 `try_borrow()` 返回 `any_ref`。权限不足时返回空引用。`property_permissions` 和 `location_access` 中的 `borrow_const`、`borrow` 分别表示只读与可写借用权限。若属性自身只读，可以从可写宿主的位置调用 `try_borrow_const()`；使用属性的直接接口时传 `host.as_const()`。成员方法及重载集的 `invoke(host, arguments)` 接受两种宿主，校验注册代并按声明的基类调整地址。

常见来源：

- `meta::make_any_ref(value)` 借用原生左值。
- `meta::make_any_ref(runtime_type, value)` 同时校验原生类型 ID、大小和对齐，类型不匹配时返回空句柄。

`any_ref` 可以写回同类型值；类型不匹配或底层类型不支持赋值时返回失败。
完全擦除的 `meta::type + void*` 构造入口仅供 any、property、view 和 serialization 内部使用。

## 运行期视图

运行期视图是轻量非拥有对象，不延长底层对象、容器元素或 wrapper 内部值的生命周期。

当前视图包括：

- `cap::optional_view` 查询可空值，`cap::owned_object_view` 访问显式独占所有者。
- `cap::sequence_view`：访问顺序容器。
- `cap::set_view`：访问集合容器。
- `cap::associative_view`：访问 key/value 关联容器。
- `cap::tuple_view` 按位置访问 pair 和 tuple。
- `cap::variant_view`：访问 variant-like 类型。

推荐通过 `any` / `any_ref` 的统一能力入口创建运行期视图：

```cpp
auto sequence = ref.capability<caors::meta::cap::sequence>();
auto optional = ref.capability<caors::meta::cap::optional>();
```

二元组和 tuple 共用 `cap::tuple`。类型 facade 的 `element_type(i)` 查询元素类型，绑定视图的 `at(i)` 保留宿主权限和元素的 const 限制。空 tuple 可以绑定，越界位置返回空引用。

对实现 `cap::sequence` 等协议的类型，可先按协议查询 facade，再绑定到具体实例：

```cpp
#include <caors/meta/cap/intrinsic_traits.h>
#include <caors/meta/cap/sequence.h>
#include <caors/meta/value.h>

#include <vector>

std::vector<int> values{1, 2, 3};

auto sequence = caors::meta::resolve<std::vector<int>>().capability<caors::meta::cap::sequence>();
auto view = sequence.bind(caors::meta::make_any_ref(values));
```

类型级 facade 保留所属类型上下文，实例由调用方管理。它把 `meta::type`
和内部函数表包装成更适合公开 API 使用的对象；实例访问仍由绑定后的 `*_view` 完成。

这些 view 通过 `meta::type` 暴露的类型能力工作，不要求容器类型本身一定注册到全局 meta
registry。`get_*_type()` 系列接口返回 `meta::type`；调用方需要 `type_id` 或名称时，
直接读取返回视图的 `id()` / `name()`。需要稳定名称、GUID、反射属性、序列化策略或多态构造的业务类型仍应显式注册。

集合和关联容器的 erased iterator 是 meta value 内部临时对象，使用 CAORS 内部资源策略分配，并在 iterator
视图析构时自动释放。它不使用用户容器的 allocator，也不会延长底层容器元素生命周期。

## 后续规划

数学值快路径的候选范围见[统一路线图](../roadmap.md#研究与复验)，
测量方法见[Benchmark 指南](../guides/benchmarking.md#math-fast-path-判断)。本页只维护当前值类型契约；
原规划说明保留在[整理前基线](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/history/2026-10-19-roadmap-baseline.md)。
