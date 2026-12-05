<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Config

本文档说明 `caors/config.h` 暴露的编译期配置入口。配置项用于把平台、编译器和项目宏折叠成稳定的
`caors::config` 常量，供库内部和用户代码查询。

## 当前范围

当前已实现：

- `caors::config::has_exceptions`：当前编译单元是否启用 C++ 异常。
- `has_background_threads`、`has_dynamic_libraries` 表示当前构建是否提供后台线程、原生动态加载。单线程 Web 两者均为 false。编译目标和系统查询见 [Platform](platform.md)。
- `caors::config::default_new_alignment`：当前标准库默认 `operator new` 对齐值。

## 异常检测

`has_exceptions` 根据编译器特性宏推导，也可以通过 `CAORS_FORCE_DISABLE_EXCEPTIONS` 强制关闭：

```cpp
if constexpr (caors::config::has_exceptions) {
  // 可以使用异常路径。
}
```

需要注意：

- 该值描述当前编译配置，不在运行期变化。
- CAORS 公共 API 仍优先返回 `caors::error` 或 `caors::result<T>` 表达失败。
- 禁用异常时，调用方不应依赖抛异常路径处理错误。

## 默认 new 对齐

`default_new_alignment` 优先读取 `__STDCPP_DEFAULT_NEW_ALIGNMENT__`，缺失时回退到
`alignof(std::max_align_t)`：

```cpp
static_assert(caors::config::default_new_alignment >= alignof(std::max_align_t));
```

该常量用于内存模块判断默认分配对齐边界，不表示所有自定义后端都只能支持这个对齐。需要更高对齐时，
仍应通过 `memory_resource::allocate(size, alignment)` 或 `caors::allocate(size, alignment)` 显式传入。

相关测试位于 `tests/config/`，测试组织规则见 [tests/README.md](../../tests/README.md)。
