<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 构建与安装

本文档说明 CAORS 的环境要求、常用构建命令、测试入口、CMake 选项和安装方式。

## 环境要求

- CMake 3.23 或更新版本。
- Ninja（使用 Ninja preset 时需要）。
- 编译器和配套标准库都须支持项目使用的 C++20 功能。CMake 在配置阶段编译[能力探针](../../cmake/checks/cxx20.cpp)，覆盖 concepts、span、source_location、bit_cast、协程句柄、Async 使用的 stop_source、stop_token、stop_callback、JSON 使用的浮点 from_chars 及 Meta 使用的 iota_view 和 transform_view。探针只编译静态库，交叉编译无需运行目标程序。

| 工具链基线 | 标准库 | 链接方式 |
| --- | --- | --- |
| Linux x86_64，GCC 12.4.0（Debian 13） | libstdc++ 12 开发头文件 | 共享、静态 |
| Linux x86_64，Clang 18.1.3（Ubuntu 24.04） | libstdc++ 14 开发头文件 | 共享、静态 |
| Windows x64，MSVC 19.38 | MSVC 工具集 14.38 配套 STL | 共享、静态 |
| Windows x64，clang-cl 18.1.8 | MSVC 工具集 14.41 配套 STL | 共享、静态 |
| Web wasm32，Emscripten 5.0.6 | SDK 自带 libc++ | 单线程静态 |

表中版本是本项目验证和维护的起点。其他组合可尝试构建。请同时核对标准库，例如 clang-cl 18.1.8 需搭配表中的 STL，14.44 的 STL 要求 Clang 19 或更新版本。

GCC 配置时运行[协程首次恢复探针](../../cmake/checks/coroutine_resume.cpp)。Debian 12 的 GCC 12.2 在条件表达式中使用 `co_await` 时，首次恢复可能没有进入等待点。出现 `CAORS_COROUTINE_NOT_POSTED` 时配置停止，请使用 GCC 12.4 或更新版本。此检查同样适用于禁用异常的构建。

Windows x64 使用 cl 时建议选择 14.41 工具集。MSVC 19.44.35230 在协程形参移动构造抛异常时可能跳过帧释放。CMake 对 MSVC 运行[帧释放探针](../../cmake/checks/coroutine_frame_cleanup.cpp)，先用全零存储检查正常销毁和异常释放，通过后再检查 `0xFF` 填充。若出现 `CAORS_FRAME_LEAK`，配置会停止。判断依据是实际运行结果，clang-cl 不执行此 MSVC 专项。

- 原生构建及通过 `add_subdirectory` 引入源码时自动检查。消费安装包时不重复检测。
- 关闭异常时，帧释放检查标为不适用。交叉编译需要配置 `CMAKE_CROSSCOMPILING_EMULATOR` 才能执行适用的运行检查，缺少模拟器时标为未验证。执行失败或输出异常时配置停止，请核对运行环境。
- 默认使用当前构建配置，多配置生成器使用首个配置，可通过 `CMAKE_TRY_COMPILE_CONFIGURATION` 指定。成功结果缓存在构建目录，探针源码、检查模块、编译器、工具链文件或相关编译选项变化时重新检测。更新系统标准库或 SDK 后建议使用新构建目录。
- 评估新工具集时还需运行 `caors.async.runtime` 中的跨执行器投递和异常释放用例。

配置提示缺少 C++20 能力时，先核对错误中的编译器路径和版本，以及它实际选用的标准库。仅提高 `CMAKE_CXX_STANDARD` 无法补齐工具链缺失的实现。更换工具链后请用独立构建目录重新配置。

Windows 下推荐直接使用 Visual Studio 2022 generator preset，它会通过 Visual Studio 安装信息定位 MSVC，不要求当前终端的 `PATH` 中已有 `cl`：

```powershell
cmake --preset windows-vs2022-debug
cmake --build --preset windows-vs2022-debug
ctest --preset windows-vs2022-debug
```

如果需要 Ninja 构建速度或与 CI 保持一致，可通过包装脚本自动定位 Visual Studio 并初始化 MSVC 环境：

```powershell
.\scripts\msvc.ps1
```

`scripts/msvc.ps1` 是 Ninja + MSVC 的标准入口。只有当前终端已经是 Visual Studio Developer
PowerShell/Command Prompt 时，才直接调用 `windows-msvc-*` preset。

## 快速开始

查看可用 preset：

```sh
cmake --list-presets
```

配置、构建并测试：

```sh
cmake --preset windows-clang-static-debug
cmake --build --preset windows-clang-static-debug
ctest --preset windows-clang-static-debug
```

使用 GCC preset：

```sh
cmake --preset linux-gcc-static-debug
cmake --build --preset linux-gcc-static-debug
ctest --preset linux-gcc-static-debug
```

preset 名称表示预期工具链组合，实际是否可用取决于当前系统和 PATH 中的编译器。

## 常用 Preset

默认使用动态库：`<平台>-<工具链>-debug/release`；静态库明确使用
`<平台>-<工具链>-static-debug/release`。preset 通过 `CAORS_LIBRARY_TYPE` 固定 CAORS 的类型，
不修改宿主的 `BUILD_SHARED_LIBS`。不使用 preset 的父工程仍可选择 `AUTO/STATIC/SHARED`。

| Preset | 用途 |
| --- | --- |
| `windows-msvc-debug/release` | Ninja + MSVC 动态库，要求开发环境 |
| `windows-clang-debug/release` | Clang 动态库 |
| `windows-clang-cl-debug/release` | clang-cl 动态库，要求开发环境 |
| `windows-vs2022-debug/release` | Visual Studio generator 动态库，普通终端可用 |
| `linux-clang-debug/release` | Linux Clang 动态库 |
| `linux-gcc-debug/release` | Linux GCC 动态库 |
| `*-static-debug/release` | 上述平台/工具链对应的静态库配置 |
| `linux-clang-asan` | 动态 Debug + AddressSanitizer |
| `linux-clang-ubsan` | 动态 Debug + UndefinedBehaviorSanitizer |

常规原生预设默认构建动态库，静态库使用 `*-static-*`。
Debug、clang-cl 与 Visual Studio presets 继续保留，CI 常规组合由[CI 策略](../engineering/ci.md)统一维护。

每个 configure preset 使用独立构建目录 `build/<preset-name>/`，不同编译器和配置不会复用同一份
CMake 缓存。

包装脚本默认依次配置、构建和测试动态库 `windows-msvc-debug`。也可以只执行一个阶段或指定其他 Ninja + MSVC preset：

```powershell
.\scripts\msvc.ps1 -Action configure
.\scripts\msvc.ps1 -Preset windows-msvc-static-release
.\scripts\msvc.ps1 -Preset windows-msvc-debug
.\scripts\msvc.ps1 -Action build -Preset windows-msvc-debug -Jobs 1
.\scripts\msvc.ps1 -Preset windows-msvc-debug -ToolsetVersion 14.41
.\scripts\msvc.ps1 -Preset windows-clang-cl-debug -ToolsetVersion 14.41 -ClangClPath C:\LLVM19\bin\clang-cl.exe
```

若 MSVC/Ninja 输出包含大量未被过滤的 showIncludes 行，可用
`ninja -C <build> -t deps <object>` 检查头依赖。对象依赖为 0 时，不能相信修改头文件后的增量结果；
应改用 Visual Studio generator，或完整清理后按当前源码构建。语言资源缺失时仅设置 VSLANG 不保证改变诊断语言。

`-Fresh` 只重建 CMake 缓存，不等于清理全部对象文件。恢复旧构建目录、变更编译器或发现头文件依赖记录不完整时，
应在初始化工具链后用 `cmake --build --preset <preset> --clean-first` 执行干净重建，不能把旧对象当作本轮验收。
普通 PowerShell 先执行 MSVC 包装脚本的 configure 动作，再在同一进程内调用 clean-first 构建。

切换 worktree、移动源码目录或需要丢弃旧 CMake cache 时，使用 `-Fresh` 让 CMake 重新生成缓存：

```powershell
.\scripts\msvc.ps1 -Preset windows-msvc-static-debug -Fresh
```

## Android 交叉编译

以下命令使用 NDK r29、arm64-v8a 和 API 28 构建 Release 共享库。将 `ANDROID_NDK_HOME` 指向 NDK 根目录。构建静态库时改用 `-DCAORS_LIBRARY_TYPE=STATIC`，并使用独立的构建和安装目录。两种方式都使用共享的 libc++。

```sh
cmake -S . -B build/android-shared -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_shared \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE=Release \
  -DCAORS_LIBRARY_TYPE=SHARED -DCAORS_BUILD_TESTING=OFF -DCAORS_BUILD_EXAMPLES=OFF
cmake --build build/android-shared
cmake --install build/android-shared --prefix "$PWD/build/android-shared/sdk"
```

完整库需要标准库提供停止令牌和浮点 `std::from_chars`。NDK r27d 的默认配置无法通过这两项检查。交叉编译和链接不能证明设备运行正常。打包应用时还需检查所有原生依赖和 APK 的 [16 KB 页对齐](https://developer.android.com/guide/practices/page-sizes)，并在对应设备上验证。

### Android 模拟器专项测试

在 x86_64 模拟器上使用独立的静态测试构建。通过 `adb devices` 确认已启动的设备序列号。以下命令在仓库根目录执行，示例设备的预期页大小为 4096 字节。

```sh
cmake -S . -B build/android-tests -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_static \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE=Release \
  -DCAORS_LIBRARY_TYPE=STATIC -DCAORS_BUILD_TESTING=ON \
  -DCAORS_BUILD_EXAMPLES=OFF -DCAORS_BUILD_EXAMPLE_TESTING=OFF
cmake --build build/android-tests --target caors_platform_system_test \
  caors_memory_virtual_arena_test caors_execution_thread_pool_test \
  caors_async_runtime_test caors_background_test caors_integration_background_async_test
python scripts/android_tests.py build/android-tests --serial emulator-5554 --page-size 4096
```

切换到 16 KB 镜像时复用同一批程序，指定对应的序列号和 `--page-size 16384`。
[测试脚本](../../scripts/android_tests.py)通过 `adb` 核对系统页大小后才上传程序，任一测试失败即停止，并清理本次创建的设备临时目录。
模拟器结果仅覆盖该镜像和 ABI，ARM 特性探测需在 ARM 目标上另行验证。

## 构建并行度与内存

默认建议不指定 `-j` 或 `--parallel`，让 Ninja、Visual Studio 等底层构建工具采用自身默认并行度：

```powershell
.\scripts\msvc.ps1 -Action build -Preset windows-msvc-static-debug
```

如果模板密集目标并行编译时发生内存不足，应根据可用内存主动降低并行度。最稳妥的诊断和低内存
构建方式是单任务：

```powershell
.\scripts\msvc.ps1 -Action build -Preset windows-msvc-static-debug -Jobs 1
```

需要兼顾速度时，可从逻辑 CPU 数量的一半或更低值开始尝试，例如 `-j 4`，再根据峰值内存调整；
CPU 数量不是硬性依据，内存容量和单个编译任务的占用更重要。也可以通过
`CMAKE_BUILD_PARALLEL_LEVEL` 为当前开发环境设置默认并行度，而不把机器相关数值写入项目 preset。

## 测试

测试说明见 [tests/README.md](../../tests/README.md)。这里仅保留常用入口：

```sh
ctest --preset windows-clang-static-debug
ctest --preset linux-gcc-static-debug
```

## CMake 选项

开发依赖按需获取；首次配置、源码缓存、离线开关与锁超时见[第三方依赖指南](third-party-dependencies.md)。

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `CAORS_LIBRARY_TYPE` | `AUTO` | CAORS 独立链接类型：AUTO、STATIC、SHARED |
| `BUILD_SHARED_LIBS` | 未设置时按目标平台选择 | 宿主全局选项，仅在 CAORS 链接类型为 AUTO 时跟随 |
| `CAORS_BUILD_TESTING` | 顶层 `ON`，子项目 `OFF` | 是否构建测试目标；还需 BUILD_TESTING 启用 |
| `CAORS_BUILD_EXAMPLES` | 顶层项目为 `ON` | 是否构建示例目标 |
| `CAORS_BUILD_EXAMPLE_TESTING` | `ON` | 测试启用时是否同时构建示例 |
| `CAORS_BUILD_BENCHMARKS` | `OFF` | 是否构建 benchmark 目标 |
| `CAORS_ENABLE_ASAN` | `OFF` | 是否为 CAORS 及其链接目标启用 AddressSanitizer；当前支持 Clang/GCC |
| `CAORS_ENABLE_WARNINGS` | `ON` | 是否为 CAORS 自有目标开启编译警告 |
| `CAORS_ENABLE_PEDANTIC_WARNINGS` | `OFF` | 是否启用严格标准扩展警告，例如 `-Wpedantic` |
| `CAORS_WARNINGS_AS_ERRORS` | `ON` | 是否将 CAORS 自有目标的编译警告视为错误 |
| `CAORS_USE_DEBUG_OUTPUT` | `OFF`，Debug preset 为 `ON` | 是否启用调试输出宏 |
| `CAORS_USE_LOG` | `OFF`，Debug preset 为 `ON` | 是否启用日志宏 |
| `CAORS_USE_LOG_SEVERITY` | `0` | 日志最低级别宏 |

默认将 CAORS 自有目标已启用的编译警告视为错误（GCC/Clang 的 `-Werror`、MSVC 的 `/WX`）。
选项只作用于目标本身，不传递给链接它的宿主或第三方目标；不等于启用编译器所有可选警告。
MSVC 的 C4251/C4275（当前统一工具链的 C++ DLL 接口边界）及 C4324（显式对齐的预期填充）
在 CAORS 目标上有明确例外；不以此承诺稳定 ABI。其他 `/W4` 诊断仍作为错误。
只抛异常的 void 任务允许没有成功返回路径，MSVC C4702 仅在对应任务调用模板内局部豁免。

已有构建目录保留缓存值，需要显式启用新默认时使用 `-DCAORS_WARNINGS_AS_ERRORS=ON`。
临时关闭全部警告提升（保留普通警告）：

```sh
cmake --preset windows-clang-static-debug -DCAORS_WARNINGS_AS_ERRORS=OFF
```

`CAORS_ENABLE_WARNINGS=OFF` 会关闭本模块设置的全部警告。

开启严格标准扩展警告：

```sh
cmake --preset windows-clang-static-debug -DCAORS_ENABLE_PEDANTIC_WARNINGS=ON
```

构建 benchmark：

```sh
cmake --preset windows-clang-static-debug -DCAORS_BUILD_BENCHMARKS=ON
cmake --build --preset windows-clang-static-debug --target caors_benchmarks
```

Linux 下验证共享库与插件：

```sh
cmake --preset linux-clang-debug
cmake --build --preset linux-clang-debug
ctest --preset linux-clang-debug
```

Linux 下启用 AddressSanitizer：

```sh
cmake --preset linux-clang-asan
cmake --build --preset linux-clang-asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 ctest --preset linux-clang-asan
```

`CAORS_ENABLE_ASAN` 使用目标级编译和链接选项，并通过 `caors::caors` 传播到测试及插件目标，避免
共享边界两侧混用 sanitizer ABI。当前只接受 Clang 或 GCC；其他编译器会在配置阶段报错。完整的
人工验证步骤见 [Linux 验证执行清单](../engineering/checklists/linux-validation.md)。

## 示例

示例说明见 [examples/README.md](../../examples/README.md)。

在本项目 CMake 内部链接库目标：

```cmake
target_link_libraries(your_target PRIVATE caors::caors)
```

## 安装

构建后可安装到指定目录：

```sh
cmake --install build/<preset-name> --prefix <install-prefix>
```

当前安装内容包括：

- Static 或 Shared 库文件；Windows Shared 安装同时包含 import library 和 DLL。
- `include/caors/` 公共头文件，其中 `version.h` 由 `version.h.in` 生成。
- `lib/cmake/caors/caorsConfig.cmake` 包配置文件。
- `lib/cmake/caors/caorsConfigVersion.cmake` 版本匹配文件。
- `lib/cmake/caors/caorsTargets.cmake` 导出目标文件。
- `share/doc/caors/LICENSE` 许可证文件。

安装后，外部项目可通过 Config 模式查找并链接：

```cmake
find_package(caors CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE caors::caors)
```

仅使用基础模块的工具可以按组件接入。安装包提供 `base`、`platform`、`memory`、`containers`、`identity`、`core`、`data`、`meta`、`events`、`diagnostics`、`serialization_schema`、`serialization_format`、`serialization_native` 等组件；数学相关组件包括 `math`、`math_identity`、`math_meta` 和 `math_serialization`。下面的工具只请求 Base。

```cmake
find_package(caors CONFIG REQUIRED COMPONENTS base)
target_link_libraries(your_tool PRIVATE caors::base)
```

这些组件共用同一份 CAORS 库。使用数学 API 的目标链接 `caors::math` 即可获得 GLM 头文件和深度约定。需要数学反射时链接 `caors::math_meta`，同样取得 Math 的 GLM 配置。基础组件支持在消费端禁用 GLM 查找。完整 Runtime 的生产构建仍需要 GLM。共享构建中，插件与宿主通过不同的组件入口也能共用默认内存资源。静态构建按单宿主使用。组件选择控制消费依赖，当前仍交付完整库文件。

外部工程应将安装前缀加入 `CMAKE_PREFIX_PATH`，不应直接引用 CAORS 源码目录或 producer 构建目录：

```sh
cmake -S <consumer-source> -B <consumer-build> \
  -DCMAKE_PREFIX_PATH=<install-prefix>
cmake --build <consumer-build>
```

`caors::caors` 会传递 C++20、头文件目录和 Static/Shared 所需编译定义。[安装验证脚本](#安装验证脚本)
覆盖安装和迁移后的消费。普通投递只需包含对应执行器头，内置调度后端仅依赖 C++ 标准库和平台线程支持。

### Shared 运行时库

链接 Shared 安装包后，运行进程还必须能找到动态库：

- Windows：将 `<install-prefix>/bin` 加入该进程的 `PATH`；
- Linux：使用部署 RPATH，或只为目标进程设置指向 `<install-prefix>/lib` 的
  `LD_LIBRARY_PATH`；
- macOS：使用应用的部署规则或目标进程的动态库搜索路径。

不要把 CAORS DLL/SO 随意复制回源码树，也不要永久修改开发机器的全局搜索路径。host、plugin 和
其他跨边界模块仍需遵守相同编译器、标准库、架构和运行时兼容性要求。

### 读取 CAORS 目标系统

加载 `caors::platform` 后，可读取 [caors-build](#单独使用-caorsbuild) 探测的目标系统，无需额外加载构建工具。
源码和安装包都提供此属性。交叉编译时它描述 CAORS 的目标平台，例如在 Windows 上构建 Web 包时值为 `Emscripten`。

```cmake
get_target_property(target_system caors::platform CAORS_TARGET_SYSTEM)
```

### 单独使用 CaorsBuild

[caors-build](https://github.com/synchronized/caors-build/tree/v0.3.0) 独立发布构建工具。其版本独立于运行库。
可单独配置该工程并执行安装，或从已配置的 CAORS 构建目录运行
`cmake --install build/windows-msvc-debug --component CaorsBuild --prefix build/tools`。
用安装前缀配置消费端的 `CMAKE_PREFIX_PATH`，按工具自己的版本范围查找。
同一次配置先在父工程加载工具，再引入 CAORS。CAORS 源码入口保留为[自举脚本](third-party-dependencies.md#首次准备和离线构建)，
无预加载模块或指定包时会按固定摘要获取工具。

```cmake
find_package(CaorsBuild 0.3.0...<0.4 CONFIG REQUIRED)
caors_detect_platform(PREFIX target)
caors_resolve_linkage(OUT_VAR mode REQUEST AUTO)
```

独立构建时，CAORS 开启 IDE 目录分组，运行库、组件和测试分别位于 `Runtime`、`Components` 和 `Tests`。
嵌入时，是否显示目录由父工程控制。父工程加载 CaorsBuild 后可指定统一前缀，例如

```cmake
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
caors_add_subdirectory(../caors-core BINARY_DIR caors FOLDER Dependencies/Caors)
```

此时运行库位于 `Dependencies/Caors/Runtime`。使用普通 `add_subdirectory` 时沿用相对目录。
测试筛选见[测试指南](../../tests/README.md#按标签筛选)。

`target_SYSTEM` 和 `target_ARCH` 表示目标，`target_HOST_SYSTEM` 与 `target_HOST_ARCH` 表示宿主。
加载本身不启用语言、不下载依赖。启用 CXX 后可调用 `caors_detect_compiler(PREFIX tool LANGUAGE CXX)`，
分别读取 `tool_ID`、`tool_VERSION` 和 `tool_FRONTEND_VARIANT`。
对已创建的自有目标使用 `caors_target_warnings(app LEVEL STRICT WARNINGS_AS_ERRORS ON)`。
GCC 或 GNU 前端的 Clang 可用 `caors_target_sanitizers(app SANITIZERS address undefined)`，
需工具链提供相应运行库。静态库将链接选项传给最终链接目标。

父工程可用 [caors_configure_dependencies](third-party-dependencies.md#父工程统一缓存策略) 统一指定缓存根、离线策略和锁超时。
引入锁定源码依赖时，见 [caors_add_dependency 与源码缓存](third-party-dependencies.md#引入-cmake-子工程)。

需要设置测试属性时可选用 `include("${CaorsBuild_DIR}/caors_testing.cmake")`。宿主自行启用 CTest，
用原生 `add_test` 注册后，在同一目录调用 `caors_configure_test(my_test MODULES math TYPE integration TIMEOUT 90)`。

### 安装验证脚本

维护者可以在 producer 已配置并构建后运行完整验证：

```sh
cmake \
  -DCAORS_PRODUCER_BUILD_DIR=build/<producer> \
  -DCAORS_INSTALL_PREFIX=build/installed-package/<mode>-prefix \
  -DCAORS_CONSUMER_BUILD_DIR=build/installed-package/<mode>-consumer \
  -DCAORS_RELOCATION_PREFIX=build/installed-package/<mode>-relocated-prefix \
  -DCAORS_RELOCATED_CONSUMER_BUILD_DIR=build/installed-package/<mode>-relocated-consumer \
  -DCAORS_BUILD_CONFIG=Release \
  -DCAORS_SHARED=<ON-or-OFF> \
  -P cmake/caors_verify_installed_package.cmake
```

脚本会清空四个输出目录。它们必须位于当前仓库的 `build/` 下，彼此及与 producer 目录均不能相同或嵌套。
脚本先安装并验证原前缀，再将整棵安装树移动到 `CAORS_RELOCATION_PREFIX`，在全新的构建目录重复验证。
完成后只保留迁移后的安装树。两轮都沿用 producer 的生成器、平台和工具集，检查实际加载的
`caors` 和 `CaorsBuild` 配置文件来自本轮前缀，并构建和运行[消费测试](../../tests/installed_package/consumer/CMakeLists.txt)。
测试覆盖组件与数学接口、序列化、稳定类型身份跨进程读写、Execution、Async 协程和宿主链接。

常见问题：

- `find_package` 找不到 CAORS：确认传入的是安装前缀，而不是 producer 构建目录；
- 找到错误版本：清理 consumer cache，并检查 `caors_DIR` 是否位于预期前缀；
- Shared consumer 启动失败：检查目标进程的动态库搜索路径，不要用另一个构建目录中的 DLL/SO；
- 移动安装树后仍引用旧路径：必须使用全新的 consumer 构建目录重新配置。

## 嵌入宿主与依赖复用

`CAORS_LIBRARY_TYPE` 为 `AUTO`（默认）、`STATIC` 或 `SHARED`，AUTO 跟随 `BUILD_SHARED_LIBS`，
包括明确设置的 OFF。未设置时 Windows、Linux、Darwin、FreeBSD 和 Android 默认共享库，Emscripten 默认静态库，
其他系统需要显式指定。Emscripten 拒绝共享库。显式模式不改变宿主全局选项。导出宏与测试使用 CAORS 实际模式；子项目默认关闭自身测试。
测试启用还需 `BUILD_TESTING`；关闭测试不创建 Catch2，关闭 benchmark 不创建 ctrack。
外部 Catch2 需要同时提供 `Catch2::Catch2` 和 `Catch2::Catch2WithMain`，已验证版本为 3.15.0；
通过包元数据或 `Catch2_VERSION` 声明实际版本。外部 ctrack 使用 `ctrack_VERSION=1.1.0`。
未知或不同版本会给出明确配置错误；不静默组合内外两套测试框架。

日志使用 `CAORS_USE_DEBUG_OUTPUT`、`CAORS_USE_LOG`、`CAORS_USE_LOG_SEVERITY`。
静态 CAORS 默认启用 PIC，宿主显式设置 `CMAKE_POSITION_INDEPENDENT_CODE` 时按其设置。
动态库默认隐藏内部符号，通过公共导出声明暴露 API；SONAME 使用 major.minor，
CMake 包兼容匹配限制在同一 minor，不保证任意工具链 C++ ABI 或多版本对象混用。
