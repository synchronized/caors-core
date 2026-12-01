<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Error

本文档说明 CAORS 的错误状态和结果类型。Meta 和 Serialization 目前使用通用错误。动态库和显式原生身份登记各自使用独立的错误枚举。

## 设计目标

第一阶段解决几件事：

- 用 `caors::errc` 表达跨模块通用错误码。
- 用 `caors::error_domain` 保留错误来源模块。
- 用 `caors::error` 表达轻量错误状态，不分配动态消息。
- 用 `caors::result<T>` 表达携带值的轻量返回结果。
- 用 `caors::result<void>` 表达需要统一 `result` 流程但没有返回值的结果。
- 让 `caors::errc` 可以转换为 `std::error_code`，方便接入标准库生态。

详细诊断由调用层单独保存。

## 核心概念

### errc

`errc` 是 CAORS 的通用错误码，类似 `std::errc` 的项目内版本：

```cpp
std::error_code code = caors::errc::invalid_type;
```

转换后的 `std::error_code` 使用 `caors::error_category()`。这适合和标准库、日志系统或上层工具链
互操作。

### error_domain

`error_domain` 描述错误来源：

```cpp
caors::error error{caors::error_domain::meta, caors::errc::invalid_field};
```

同一个通用错误码在不同模块可能有不同含义。比如 `duplicate_name` 可能来自 meta 类型注册，也可能
来自对象类型或序列化 schema 注册。`error_domain` 用来保留这层边界。

### error

`error` 是不分配内存的轻量状态对象。布尔上下文中 `true` 表示失败，`false` 表示成功：

```cpp
caors::error status = caors::registration::type_<actor>("game.actor").commit();

if (status) {
  std::error_code code = status.code();
}
```

默认构造的 `error` 表示成功。`succeeded()` / `failed()` 仍可用于需要显式表达状态的代码。

### 公共注册 API

公共注册 API 统一返回 `caors::error`：

```cpp
caors::error status = caors::registration::type_<actor>("game.actor").commit();

if (status.domain() == caors::error_domain::meta &&
    status.value() == caors::errc::duplicate_name) {
  // 处理 meta 类型重名。
}
```

重复注册同一个稳定名称会返回 `errc::duplicate_name`：

```cpp
caors::registration::type_<actor>("game.actor").commit();
caors::error status = caors::registration::type_<enemy>("game.actor").commit();
// status.value() == caors::errc::duplicate_name
```

异步或跨阶段 API 可以用 `errc::pending` 表示结果尚未完成，用 `errc::cancelled`
表示调用方已取消请求：

```cpp
caors::error status = request.result();
if (status.value() == caors::errc::pending) {
  // 稍后再查询。
}
```

序列化按 inline value 展开对象、容器、指针和 wrapper 时，如果超过
`serialization::context::limits.max_depth`，会返回 `errc::recursion_limit`：

```cpp
caors::serialization::context context{};
context.config.limits.max_depth = 8;

auto result = caors::to_json(context, node);
if (result.failed() && result.error().value() == caors::errc::recursion_limit) {
  // 检查是否存在自环、父指针或过深嵌套。
}
```

### rethrow_as

跨模块 API 边界可以用 `rethrow_as()` 保留底层错误码，并替换为当前模块的错误来源域：

```cpp
caors::error status = caors::registration::type_<actor>("game.actor")
                          .serialization()
                          .field("id")
                          .commit();
return caors::rethrow_as(status, caors::error_domain::serialization);
```

如果底层错误码在当前模块有更准确的对外语义，可以只声明这一处差异：

```cpp
return caors::rethrow_as(status,
                         caors::error_domain::serialization,
                         caors::errc::duplicate_component,
                         caors::errc::duplicate_field);
```

### result

通过 `<caors/base/result.h>` 或 `<caors/result.h>` 使用 `caors::result<T, E>`。结果只构造成功值或错误中的一个。默认错误类型为 `caors::error`，也可以直接使用模块自己的枚举或对象。错误值无需可转换为 bool；分支由构造方式决定。

```cpp
enum class parse_error { missing, invalid };

caors::result<int, parse_error> read_count(bool present) {
  if (!present) {
    return caors::unexpected{parse_error::missing};
  }
  return 42;
}
```

- `has_value()`、`succeeded()` 和布尔转换检查成功分支。先检查 `failed()` 再用 `error()` 取回错误。
- `value()` 检查分支，失败时抛出 `std::bad_variant_access`。禁用异常的标准库会终止程序。`*` 和 `->` 要求成功。
- `value_or(fallback)` 在失败时返回备用值，对右值结果可以移出成功值。构造、复制和移动期间，值或错误抛出的异常直接传给调用方。
- `std::in_place` 支持原地构造不可移动的值。T 可以没有默认构造函数；T 和 E 均不可为引用。跨分支赋值要求值或错误至少一方可无异常移动构造，以便在另一方构造失败时保留原分支。

旧调用方请将成功返回 `{{}, value}` 改为 `return value;`，失败返回 `{status, {}}` 改为 `return caors::unexpected{status};`。读旧 `.status` 字段的代码应先检查分支；成功时用 `value()` 或解引用，失败时用 `error()`。原有 `ok` 和 `fail<T>` 工厂继续可用。跨动态库传递结果的宿主和模块需要一起重编译。

### result<void>

`result<void>` 用于没有返回值、但需要和 `result<T>` 保持同一套流程语义的 API：

```cpp
caors::result<void> status = caors::ok();

if (!status) {
  return status.error();
}
```

如果一个 API 只表达“成功或失败”，没有结果值、没有后续组合流程，仍优先直接返回 `caors::error`。
`result<void>` 更适合需要和泛型 `result<T>` 统一处理的场景，例如批处理步骤、异步流程节点或后续可能扩展值结果的 API。

## 动态库错误

`platform::shared_library::open` 返回 `result<shared_library, platform::library_errc>`。空路径和含零字符的路径返回 `invalid_path`。原生加载失败时，若确认指定文件不存在，返回 `not_found`；其余加载失败返回 `load_failed`。禁用动态加载的目标对有效路径返回 `unsupported`。

`close()` 返回 `result<void, platform::library_errc>`。成功或已关闭时结果为真，卸载失败时错误为 `close_failed`，库对象保留句柄和路径。原来用 `if (status)` 检查旧 `error` 失败的代码应改为 `if (!status)`。宿主可直接比较枚举，也可用标准错误码统一报告不同模块的失败。

```cpp
auto loaded = caors::platform::shared_library::open(path);
if (!loaded) {
  std::error_code code = loaded.error();
  report(code);
}
```

错误分类由提供加载接口的 Runtime 拥有，保存并使用错误码期间该 Runtime 须保持加载。

## 后续方向

- 模块可用独立错误类型表达本域失败，通过 `result<T, E>` 跨调用层传递。
- 需要详细诊断的工具链 API 可以在 `error` 之外增加诊断对象，避免让底层热路径默认承担分配成本。

## 相关入口

- 公共头文件：`include/caors/error.h`。
- 行为测试：`tests/error/`。
