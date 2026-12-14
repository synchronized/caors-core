<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Error

Base 的 `caors::error` 透传一个整数值及其标准错误分类。默认构造或数值为零表示成功，使用 `status.ok()` 检查成功，`status.failed()` 检查失败。error 不提供布尔转换。`status.code()` 取得 `std::error_code`，供日志和跨模块诊断使用。分类由提供它的 Runtime 或动态库拥有，在使用错误期间须保持加载。宿主与模块共用同一个 CAORS Runtime，才能按同一个 CAORS 分类判等。

## 错误分类与迁移

| 调用来源 | 失败类型 | 示例 |
| --- | --- | --- |
| 基础设施和现有任务接口 | `caors::errc` | `pending`、`cancelled`、`out_of_memory` |
| 类型、枚举、注册表及成员校验 | `caors::meta::registration_errc` | `duplicate_name`、`duplicate_guid`、`inconsistent_type_model` |
| 读写、codec 和注册时的 schema 校验 | `caors::serialization::errc` | `invalid_field`、`not_found`、`recursion_limit` |
| 动态库加载与关闭 | `caors::platform::library_errc` | `invalid_path`、`load_failed` |

Base 状态入口是 `caors/base/error.h`。Meta 与序列化分别提供 `caors/meta/error.h` 和 `caors/serialization/error.h`。跨模块 API 可直接返回收到的 `caors::error`，应用定义的标准错误分类也可通过 `std::error_code` 传入。旧版的 `error_domain` 和 `rethrow_as` 已移除。需要转换含义时，比较来源枚举后显式返回目标枚举。

### 公共注册 API

`commit()`、`validate()` 和批量注册返回的状态保留最先报告的失败。一个注册调用既可能遇到 Meta 身份冲突，也可能遇到序列化字段校验失败。旧代码中的 `status.domain()` 和 `status.value() == caors::errc::…` 应合为带分类的比较。单独的 `value()` 是该分类内的数字，不能用于跨分类判等。

```cpp
caors::error status = caors::meta::registration::type_<actor>(registry, "game.actor").commit();
if (status == caors::meta::registration_errc::duplicate_name) {
  // 处理已被其他类型使用的名称。
}
```

Base 枚举构造仍支持常量求值。模块枚举转换为状态时取得对应 Runtime 的分类。保留的错误原因沿用原来的数值，错误分类和 `caors::error` 布局已变动，宿主、插件及使用这些类型的消费者须一起重编译。持久数据或外部协议应定义自己的错误编码。

### 跨模块诊断报告

在提供错误分类的模块仍加载时，用 [caors/core/diagnostic_report.h](../../include/caors/core/diagnostic_report.h)
中的 `caors::diagnostic_report` 保存数值、分类显示名和消息。报告复制后拥有自己的文本。
分类名只用于展示，重名不表示分类相同。跨卸载保存诊断时，原 `error` 和 `std::error_code`
仍须在卸载前用完。

```cpp
caors::diagnostic_report report;
auto root = report.append_message(status, "读取资源失败");
if (root)
  (void)report.append(native_error, root);
```

`append` 返回从零开始的条目下标。父下标只能指向已有条目。报告内联保存最多 8 条记录，
分类名和消息共用 1024 字节。达到文本预算时按完整 UTF-8 码点截断，后续条目仍可保存数值。
达到条目上限后返回空。上述两种情况都设置 `truncated()` 和 `incomplete()`。
父下标非法时拒绝追加，字段编码非法时省略该字段，两者都会设置 `incomplete()`。
`at(index)` 返回借用当前报告文本的只读视图，越界返回空。

容量只限制报告自身。分类的 `message()` 可能临时分配或抛出异常。
格式化失败时保留已有信息和原错误，报告标为不完整。库自身禁用异常时跳过自动格式化。
已持有消息或需要避免调用分类格式化函数时使用 `append_message`。

是否失败由操作契约决定。可按需将报告放入 `result<T, diagnostic_report>` 的错误分支，
也可以在成功值里附带警告。报告不参与错误判等，采集失败不改变业务返回结果。

### result

通过 `<caors/base/result.h>` 使用 `caors::result<T, E>`。结果只构造成功值或错误中的一个。默认错误类型为 `caors::error`，也可以直接使用模块自己的枚举或对象。错误值无需可转换为 bool；分支由构造方式决定。

```cpp
enum class parse_error { missing, invalid };

caors::result<int, parse_error> read_count(bool present) {
  if (!present) {
    return caors::unexpected{parse_error::missing};
  }
  return 42;
}
```

- `has_value()`、`ok()` 和布尔转换检查成功分支。先检查 `failed()` 再用 `error()` 取回错误。
- `value()` 检查分支，失败时抛出 `std::bad_variant_access`。禁用异常的标准库会终止程序。`*` 和 `->` 要求成功。
- `value_or(fallback)` 在失败时返回备用值，对右值结果可以移出成功值。构造、复制和移动期间，值或错误抛出的异常直接传给调用方。
- `std::in_place` 支持原地构造不可移动的值。T 可以没有默认构造函数；T 和 E 均不可为引用。跨分支赋值要求值或错误至少一方可无异常移动构造，以便在另一方构造失败时保留原分支。两侧都支持从右值构造和赋值时可移动赋值。如果某一侧显式删除移动操作，而两侧均可复制构造和复制赋值，右值赋值会使用复制重载。同一分支内直接调用载荷的赋值操作，其异常保证由载荷决定。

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

## 不变量与诊断

`caors/base/assert.h` 提供三个宏。`CAORS_ASSERT(condition)` 在启用断言时求值一次，失败会终止进程。调用方定义 `NDEBUG` 时跳过整个表达式。必需的操作应放在断言外。

`CAORS_VERIFY(condition)` 在所有配置中求值一次并返回布尔结果。条件为假时，它向标准错误输出表达式、调用文件和行号，调用方可以根据返回值决定如何继续。`CAORS_FATAL(message)` 输出调用位置和以零结尾的消息，刷新标准错误后调用 `std::terminate()`。三个宏均可用于仅依赖 Base 的代码。

## 相关入口

- 公共头文件：`include/caors/base/error.h`。
- 行为测试：`tests/error/`。
