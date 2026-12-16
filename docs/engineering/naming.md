<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 公共名称与访问权限

C++ 公共符号使用小写下划线。基础值类型放在 `caors`，领域 API 放在所属命名空间，例如 `caors::meta`。内部实现放在 `detail`，公共示例不依赖内部类型。

- `record` 表示保存声明的记录，`view` 表示访问方式，具体有效期由所属模块规定。
- 借用查询用 `find_xxx`，不在名称里编码返回指针。执行操作用 `error`，成功还需要返回值时用 `result<T>`。
- `type_id` 表示运行期类型，`stable_type_id` 表示持久类型身份。不要从名称或运行期编号推导存档身份。

## Meta 读写访问命名

- 对象或参数的 const 限定能自然决定读写权限时，使用同名重载，例如 `any::data()` 和容器 Traits 的 `element()`。
- 同一宿主需要独立请求只读与可写访问时，成对入口采用 `xxx_const` 和 `xxx`。前者只读，后者请求可写访问，例如 `try_borrow_const()` 和 `try_borrow()`。只读句柄本身的 const 限定不决定目标是否可写。
- 操作表的两个函数指针也按此规则命名，例如 `element_const` 和 `element`。回调类型在对应操作名后加 `_fn`。成对权限字段使用相同方向，例如 `borrow_const` 和 `borrow`。只读操作始终调用只读入口，可写入口缺失时不得提升权限。
- 名称描述类型、参数传递方式或显式授权时保留必要限定，例如 `const_any_ref`、`parameter_mode::mutable_reference` 和 `allow_mutable_borrow`。
