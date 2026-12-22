<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CMake 模块

项目私有模块使用 `caors_*.cmake`，辅助函数使用 `caors_` 前缀；开发约定见
[开发规范](../docs/engineering/development.md)，使用与验证命令见[构建指南](../docs/guides/build.md)。

| 文件 | 职责 |
| --- | --- |
| [caors_version.cmake](caors_version.cmake) | 唯一维护工程版本；根 `project()` 读取 `CAORS_PROJECT_VERSION`，派生版本组件、生成头和包版本 |
| [caors_platform.cmake](caors_platform.cmake) | 检查 Emscripten 静态单线程平台约束 |
| [caors_compiler_checks.cmake](caors_compiler_checks.cmake) | 运行 [C++20 编译检查](checks/cxx20.cpp)、[GCC 首次恢复检查](checks/coroutine_resume.cpp) 和 [MSVC 协程帧释放检查](checks/coroutine_frame_cleanup.cpp)，适用范围见[构建指南](../docs/guides/build.md#环境要求) |
| [caors_dependency_catalog.cmake](caors_dependency_catalog.cmake) | 唯一维护 C++ 开发依赖版本、固定提交、下载地址、摘要及许可证 |
| [caors_dependency_providers.cmake](caors_dependency_providers.cmake) | 在工程根目录统一解析启用的依赖、已有目标与 Config 包 |
| [CaorsBuild.cmake](CaorsBuild.cmake) | 复用父工程的 [caors-build](https://github.com/synchronized/caors-build/tree/v0.2.0) 或按固定标签与 SHA-256 获取独立工具 |
| [caors_glm.cmake](caors_glm.cmake) | 源码和安装消费共用的外部 GLM 版本与配置检查 |
| [caors_warnings.cmake](caors_warnings.cmake) | 警告选项与 `caors_target_compile_warnings()`，选项只作用于目标自身 |
| [caors_verify_installed_package.cmake](caors_verify_installed_package.cmake) | 检查安装包及迁移后的独立 consumer |
| [caorsConfig.cmake.in](caorsConfig.cmake.in) | `find_package(caors)` 包配置模板，遵循 CMake 包命名约定 |

`CMakeLists.txt`、生成的 `caorsConfig.cmake`、`caorsConfigVersion.cmake` 和目标导出文件保留标准名称。
第三方模块与 CMake 自带命令不套用项目私有命名规则。
