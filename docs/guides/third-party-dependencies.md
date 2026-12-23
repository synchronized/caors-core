<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 第三方依赖与源码缓存

本页维护 CAORS C++ 公共依赖和开发依赖的获取、复用、离线、并发和缓存恢复规则。
默认版本、可接受范围、上游提交、下载地址、SHA-256、入口和许可证标识唯一维护在
[依赖清单](../../cmake/caors_dependency_catalog.cmake)，目标组装见 [vendor](../../vendor/CMakeLists.txt) 和 [profiling](../../cmake/caors_profiling.cmake)。

浏览器测试驱动独立使用 tests/web/package.json 与 package-lock.json 锁定，不进入 CMake 源码缓存或安装包；
用途与获取方式见 [Web 指南](emscripten.md)。

## 范围与目标复用

GLM 是 Math 的公共头文件依赖。链接 `caors::caors` 会取得 GLM 头文件和统一的投影配置。
没有父工程目标时，默认从锁定归档准备头文件，随 CAORS 安装头文件和上游许可证。离线首次构建需要预填 GLM 缓存。
父工程也可提供同版本的 `glm::glm-header-only` 目标和 `glm_VERSION`，此时安装包在请求数学组件或聚合入口时优先核对已有目标，缺少目标时调用
`find_package(glm ... EXACT CONFIG)`。显式冲突的坐标系、默认对齐或四元数宏会被拒绝，实际布局仍由数学头文件校验。仅请求[基础组件](build.md#安装)时无需查找 GLM。两种方式均使用纯头文件实现。

Tracy 仅在启用 [CPU 性能分析](profiling.md) 时参与解析、链接和部署。

Catch2 只用于测试，ctrack 只用于基准；不是核心库运行时或安装包的传递依赖。
父项目已提供对应目标时优先复用；Catch2 必须同时有 Catch2::Catch2 与 Catch2::Catch2WithMain，
并提供该目标对应的 Catch2_VERSION；ctrack 必须提供 ctrack::ctrack 与匹配的 ctrack_VERSION。
不完整、未知或不匹配的版本会失败，不以下载另一份同名目标掩盖冲突。
关闭测试（含 BUILD_TESTING）或基准后会跳过对应的开发依赖。

### 在父工程锁定 CAORS 的依赖

在父工程先加载同一来源的 CaorsBuild，再于 `add_subdirectory` 前调用
[`caors_declare_dependency`](#父子工程统一版本)。名称区分大小写，按下表填写。

| 名称 | 父工程可选版本 | 生效条件 |
| --- | --- | --- |
| `glm` | 精确匹配清单版本，保持公共数学头和安装包一致 | 配置 CAORS 时 |
| `Catch2` | 不低于清单版本，低于下一个主版本 | 同时启用 CAORS 测试和 BUILD_TESTING |
| `ctrack` | 不低于清单版本，低于下一个主版本 | 启用基准 |

未预先声明时仍选清单固定版本。范围只用于检查父工程显式选择的版本，不能保证范围内所有上游版本均已验证。
替换开发依赖时应验证所选归档仍提供下述入口、许可证和所需 API，并实际构建相应目标。
父工程已提供目标时仍须提供与选定版本一致的版本变量。使用 Config 包时精确查找选定版本。
这两种路径不下载归档，源码摘要不用于验证外部目标或包的文件内容。

缓存 Catch2 使用上游聚合源，并在当前 build/vendor/catch2-compat 生成 catch2/catch_all.hpp
适配头；不复制或改写共享源码。ctrack 继续使用单头目标与 CTRACK_DISABLE_EXECUTION_POLICY，
不运行其上游 CMake 项目，不引入可选 TBB、示例或测试。第三方目标不套用 CAORS 的警告即错误策略。

## 依赖来源

`CAORS_GLM_PROVIDER`、`CAORS_CATCH2_PROVIDER` 和 `CAORS_CTRACK_PROVIDER` 分别选择
`SOURCE`（默认，使用选定的归档）或 `PACKAGE`（查找精确版本的 Config 包）。示例命令
`cmake -S . -B build/local -DCAORS_GLM_PROVIDER=PACKAGE` 使用宿主提供的 GLM 包。

已有父目标时先核验该目标，禁用的开发依赖不解析。包缺失、版本不明或没有提供所需目标时停止配置，
不会回退到源码下载。配置日志记录各依赖实际选择的来源。交叉编译时，包搜索遵循工具链的
`CMAKE_FIND_ROOT_PATH` 设置。这里解析的是目标库，宿主工具由构建环境独立提供。

## 独立构建模块

通用缓存、版本解析、子工程引入与测试助手由 [caors-build](https://github.com/synchronized/caors-build/tree/v0.3.0) 维护。
[构建指南](build.md#单独使用-caorsbuild)说明如何在父工程加载工具。
源码入口 [CaorsBuild.cmake](../../cmake/CaorsBuild.cmake) 只负责 CAORS 自举和兼容检查。

## 父工程统一缓存策略

父工程先配置工具再引入 CAORS。下例假设已预填 CAORS 和 GLM 归档，并提供已锁定的 CAORS 版本、地址与摘要。

```cmake
find_package(CaorsBuild 0.3.0...<0.4 CONFIG REQUIRED)
caors_configure_dependencies(ROOT "${CMAKE_SOURCE_DIR}/vendor/cache" OFFLINE ON TIMEOUT 300)
caors_declare_dependency(caors VERSION "${core_version}" URL "${core_url}" SHA256 "${core_sha256}")
caors_add_dependency(caors OPTIONS CAORS_BUILD_TESTING OFF CAORS_BUILD_EXAMPLES OFF)
target_link_libraries(app PRIVATE caors::caors)
```

CAORS 调用 `caors_configure_dependencies(DEFAULTS ...)`，默认值只作用于当前目录及子目录。
内置依赖按字段依次采用[命令行选项](#配置与布局)、父工程全局配置、继承或本地提供的默认值。
若显式开启 `CAORS_BUILD_OFFLINE`，内置依赖始终离线。
CAORS 按 `NAME Catch2` 选择版本，使用小写 `catch2` 归档。父工程通过 caors-build
锁定 Catch2 源码时，请在 `caors_declare_dependency(Catch2 ...)` 中指定 `CACHE_NAME catch2`。
省略时默认缓存名为 `Catch2`，与 CAORS 的声明冲突。

## 父子工程统一版本

CAORS 通过 `caors_declare_dependency(... DEFAULTS ...)` 登记 GLM、Catch2 和 ctrack 的默认来源。
启用时才核对父工程锁定的版本，禁用测试和基准时不会因未使用的依赖发生版本冲突。
在调用 `caors_add_dependency(caors ...)` 前，父工程可以声明[允许替换的依赖](#在父工程锁定-caors-的依赖)。
全局策略、兼容范围和单次覆盖的完整说明见[上游接口](https://github.com/synchronized/caors-build/tree/v0.3.0#父子工程统一版本)。

## 引入 CMake 子工程

[离线父工程用例](../../tests/cmake/bootstrap_consumer/CMakeLists.txt)演示如何从独立安装包构建 CAORS。
需要安装子工程时，可用 `caors_cache_source` 获取源码后自行调用 `add_subdirectory`，
避免 `caors_add_dependency` 的 `EXCLUDE_FROM_ALL` 排除其安装规则。

## 配置与布局

| 选项 | 默认值 | 含义 |
| --- | --- | --- |
| CAORS_BUILD_CACHE_DIR | 本仓库 vendor/cache | 自举工具与内置依赖共用的缓存根目录，须为绝对路径 |
| CAORS_BUILD_OFFLINE | OFF | ON 时不下载，缺少可用源码或归档即失败 |
| CAORS_BUILD_LOCK_TIMEOUT | 300 | 等待当前依赖锁的秒数，0 表示不等待 |

`CAORS_DEPENDENCY_SOURCE_CACHE_DIR` 和 `CAORS_DEPENDENCY_LOCK_TIMEOUT` 提供回退值。
`CAORS_DEPENDENCY_OFFLINE` 与 `CAORS_BUILD_OFFLINE` 任一为 ON 都会禁止 CAORS 下载。

```text
vendor/
  CMakeLists.txt
  README.md
  cache/                       # 忽略，不进入 Git 或安装包
    archives/<name>-<sha256>.tar.gz
    sources/<name>/<sha256>/
    locks/<name>-<sha256>.lock
    staging/<name>-<short-sha>-<nonce>/
```

只共享源码与原始归档。不同 preset 的生成头、静态库和对象文件仍在各自 build 目录，不能复用编译目录。
归档 SHA-256 是缓存身份的一部分；首次解压前验证摘要，完成发布后视为只读。
源码命中检查完成记录与入口，不逐文件重新校验整棵源码树，不支持手动修改缓存内容。

## 缓存维护

在仓库根目录运行[缓存脚本](../../scripts/cache.cmake)。执行清理前先停止所有使用同一缓存的构建，核对输出的根目录和预览清单。

```sh
# 查看缓存
cmake -P scripts/cache.cmake
# 预览清理
cmake -DACTION=PRUNE -P scripts/cache.cmake
# 执行清理
cmake -DACTION=PRUNE -DAPPLY=ON -P scripts/cache.cmake
```

默认只清理 `staging` 中至少 7 天未修改且可识别的临时条目，保留源码和归档。
脚本默认查看仓库的 `vendor/cache`，不会读取某个构建目录的 CMakeCache.txt。
使用共享缓存时，在 `-P` 前加 `-DCAORS_BUILD_CACHE_DIR=<绝对路径>`。
脚本离线校验并使用缓存中的 caors-build 归档。没有归档时可用 `-DCaorsBuild_DIR=<安装包配置目录>` 指定工具。
清理源码或归档须按[上游说明](https://github.com/synchronized/caors-build/tree/v0.3.0#readme)提供非空保留清单。

## 首次准备和离线构建

独立构建先复用已加载的 CaorsBuild（版本须满足 `>= 0.3.0 且 < 0.4.0`），也可通过 `CaorsBuild_DIR` 显式指定安装包目录。
两者均未提供时，须在缓存的 `archives` 下准备 `caors-build-<sha256>.tar.gz`。
[自举入口](../../cmake/CaorsBuild.cmake)固定工具的提交和摘要，联网首次配置会下载并校验，
离线缺失或摘要不符时直接失败。此归档独立于 GLM、Catch2 和 ctrack 的源码缓存。

仅有归档时，首次离线配置使用 `CAORS_BUILD_OFFLINE=ON`，保持 `FETCHCONTENT_FULLY_DISCONNECTED=OFF`。
后者设为 `ON` 会跳过归档解压，要求 FetchContent 的源码目录已准备好。

可以在有网络的 Linux 环境先配置以填充所需依赖：

```sh
cmake --preset linux-clang-release -DCAORS_BUILD_BENCHMARKS=ON
cmake --preset linux-clang-release -DCAORS_BUILD_OFFLINE=ON
```

其他 preset 指向相同缓存后即可离线配置；Windows 工具链初始化仍遵循[构建指南](build.md)。
离线机器可以预先复制同协议缓存的 archives 和 sources，不复制正在写入的目录、locks 或 staging。
普通依赖只有归档也可离线解压；只有完整源码也可命中。路径和归档摘要必须匹配清单，不能改名绕过校验。

仅构建核心库和示例、完全不获取测试与基准依赖：

```sh
cmake --preset linux-clang-release -DCAORS_BUILD_TESTING=OFF -DCAORS_BUILD_BENCHMARKS=OFF -DCAORS_BUILD_OFFLINE=ON
```

源码发布归档不包含被忽略的 vendor/cache；单独源码包不承诺首次离线运行测试。
发布前需验证归档的联网冷配置和预填缓存离线配置；实际交付范围由对应版本及 Release 维护。

## 并发、损坏与恢复

缓存函数按依赖名和归档摘要加锁，持锁覆盖检查、下载、解压和完成发布；不同依赖使用不同锁。
下载进入唯一 staging，校验成功才发布归档；源码入口和完成记录准备好后再重命名发布。
使用操作系统文件锁，函数返回或进程退出释放；锁文件存在不表示仍被占用，不按时间戳强行删锁。
只支持同一主机上遵循此协议的进程，不承诺分布式锁，也不能保护同时操作同一 build 目录的两个 Ninja。

离线缺失、坏摘要、不完整源码、超时或下载失败均明确报错。不会自动删除已有归档或源码；
失败 staging 保留路径用于排查；Windows 路径较深时可配置较短的本地缓存根目录。恢复时使用新缓存根目录，或确认没有活跃写入者后将损坏项移走重试。
跨仓库复用必须统一缓存键、完成标记及锁协议；配置相同物理目录不代表兼容 Granit/Gneiss 的既有格式。
CI 的依赖缓存仅保存 archives/sources，按平台、依赖集合及清单/缓存实现摘要区分；不包含编译产物、锁或失败暂存。[Windows 编译缓存](../engineering/ci.md#windows-编译缓存)单独管理。

## 使用本地归档复验自举

先安装独立 CaorsBuild，并将单根目录的 CAORS 源码归档按
`archives/caors-<sha256>.tar.gz` 放入缓存。缓存另需 GLM 归档，无需 caors-build 归档。
在已初始化工具链的终端运行以下命令，变量分别指向工具安装前缀、缓存绝对路径、源码版本与归档摘要。

```sh
cmake -S tests/cmake/bootstrap_consumer -B build/bootstrap -G Ninja \
  -DCMAKE_PREFIX_PATH="$prefix" -DCACHE_ROOT="$cache" -DCORE_VERSION="$version" -DCORE_SHA256="$digest"
cmake --build build/bootstrap
ctest --test-dir build/bootstrap --output-on-failure
```

## 来源与许可证

GLM 采用其 MIT 许可选项，许可文本在 `copying.txt`。Catch2 为 BSL-1.0，ctrack 为 MIT，上游许可文本分别位于源码根目录的 LICENSE.txt 和 LICENSE。
源码来源与固定摘要见依赖清单。
