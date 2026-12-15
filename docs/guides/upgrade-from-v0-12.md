<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 从 v0.12.0 升级到 v0.13.0

适用于使用 v0.12.0 头文件、二进制或插件的宿主。请按 v0.13.0 的头文件和运行库一起升级。
先固定同一个源码提交，清空独立构建目录中的旧包引用，再重编译全部调用方、运行时和插件。
保留旧前缀以便整套回退。不可将新头文件和旧运行时混用。

## 迁移公共符号

C++ 限定名变化不改变头文件路径或 CMake 目标。以 `caors::events` 为例，仍用该目标链接，
源文件中的 `caors::events::connection` 改为 `caors::connection`。

| v0.12.0 的 C++ 名称 | v0.13.0 |
|---|---|
| `caors::base::steady_clock`、`caors::base::error` | `caors::steady_clock`、`caors::error` |
| `caors::core::byte_buffer`、`caors::memory::allocator<T>` | `caors::byte_buffer`、`caors::allocator<T>` |
| `caors::containers::vector<T>`、`caors::identity::guid` | `caors::vector<T>`、`caors::guid` |
| `caors::execution::executor_ref`、`caors::async::task<T>` | `caors::executor_ref`、`caors::task<T>` |
| `caors::data::value_path`、`caors::data::value_patch` | `caors::value_path`、`caors::value_patch` |
| `caors::data::path_error`、`caors::data::patch_error` | `caors::value_path_error`、`caors::value_patch_error` |
| `caors::platform::shared_library`、`caors::diagnostics::logger` | `caors::shared_library`、`caors::logger` |

检查前置声明、显式实例化、函数指针和依赖 ADL 的未限定调用。模板特化按[定制点](../reference/traits.md)
移到主模板所在命名空间。错误码枚举可通过标准库隐式转换，调用 `make_error_code` 时保持 ADL 可见。
移除旧的 using 指令，避免为多套 API 保留同名别名。

`caors::meta::value_path` 仍指原生反射路径。Jobs、Meta、Serialization、数学算法和跨领域适配
继续按领域限定。类型持久身份沿用原 GUID，不能从新限定名推算。用已有数据样本复测
[字段迁移与稳定身份](../reference/serialization.md)。

## 更新行为与部署

使用[日志快捷接口](../reference/diagnostics.md#频道和路由)时保留宿主路由的强引用。
原同步 `logger log;` 和回调写法仍可用。更新日志级别分支以处理 trace 和 fatal，
检查缓冲每槽是否容得下调用位置。共享记录的宿主、接收端与插件须一起重新编译。

1. 将 error 的失败判断改为 `status.failed()`，成功判断用 `status.ok()`。
   result 的布尔转换仍表示成功。按[错误处理](../reference/error.md)分别检查两类分支。
2. 更新异步完成与取消路径。等待者撤回后，写入器须由生产者保留至后端停止访问。
   [完成源](../reference/tasks.md)交付后不再保活结果，按需保留共享操作。
3. 检查字节缓冲、完成源、操作失败、日志记录和作业选项的布局变化。
   即使未使用新字段也要共同重编译。卸载前按[插件指南](plugin-integration.md)排空回调，
   比对构建配置，确认跨库对象的释放路径。
4. 明确链接选择。AUTO 遵守宿主显式设置的 BUILD_SHARED_LIBS，包括 OFF。
   需要固定链接时按[构建指南](build.md)指定 CAORS_LIBRARY_TYPE。
   安装到新前缀后再移动前缀，确认消费者只从新位置找到目标和运行时。
5. 用实际公共入口验证成功、取消、恢复失败和关闭，并复测历史存档。
   [独立消费者](../../tests/installed_package/consumer/CMakeLists.txt)演示安装消费和跨进程检查。
