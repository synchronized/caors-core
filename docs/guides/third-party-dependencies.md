<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 第三方依赖与源码缓存

本页维护 CAORS C++ 公共依赖和开发依赖的获取、复用、离线、并发和缓存恢复规则。
默认版本、可接受范围、上游提交、下载地址、SHA-256、入口和许可证标识唯一维护在
[依赖清单](../../cmake/caors_dependency_catalog.cmake)，目标组装在 [vendor](../../vendor/CMakeLists.txt)。

浏览器测试驱动独立使用 tests/web/package.json 与 package-lock.json 锁定，不进入 CMake 源码缓存或安装包；
用途与获取方式见 [Web 指南](emscripten.md)。

## 范围与目标复用

GLM 是 Math 的公共头文件依赖。链接 `caors::caors` 会取得 GLM 头文件和统一的投影配置。
没有父工程目标时，默认从锁定归档准备头文件，随 CAORS 安装头文件和上游许可证。离线首次构建需要预填 GLM 缓存。
父工程也可提供同版本的 `glm::glm-header-only` 目标和 `glm_VERSION`，此时安装包在请求数学组件或聚合入口时优先核对已有目标，缺少目标时调用
`find_package(glm ... EXACT CONFIG)`。显式冲突的坐标系、默认对齐或四元数宏会被拒绝，实际布局仍由数学头文件校验。仅请求[基础组件](build.md#安装)时无需查找 GLM。两种方式均使用纯头文件实现。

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

宿主可通过源码入口 `cmake/CaorsBuild.cmake` 或 `find_package(CaorsBuild CONFIG REQUIRED)`
加载 `caors_cache_source`。加载时不会启用编译器，也不会设置下表中的工程选项。
底层入口要求绝对缓存根、离线策略和非负整数锁超时均有明确值，可通过下文的全局配置提供。输出变量接收只读源码目录。

```cmake
caors_cache_source(dependency_source
  NAME "${name}" URL "${url}" SHA256 "${sha256}" MARKER "${entry}"
  ROOT "${cache_root}" OFFLINE ON TIMEOUT 30)
```

可选的 `CACHE_NAME` 仅改变缓存路径和锁使用的名称，默认与 `NAME` 相同。
例如 CAORS 按 `NAME Catch2` 选择版本，使用 `CACHE_NAME catch2` 复用已有小写归档。

缓存命中时核对完成标记和入口文件。严格验收如需重新解包，应另选干净缓存根并提供已校验的归档。
可参考[独立消费测试](../../tests/cmake/build_consumer/CMakeLists.txt)。

## 父工程统一缓存策略

加载 CaorsBuild 后，在使用依赖和进入子目录之前配置一次。以下示例假定宿主已提供 libuv 的来源和摘要。

```cmake
caors_configure_dependencies(
  ROOT "${CMAKE_SOURCE_DIR}/vendor/cache"
  OFFLINE ON
  TIMEOUT 300)

caors_declare_dependency(libuv VERSION 1.52.1
  URL "${libuv_url}" SHA256 "${libuv_sha256}")

# 子目录中无需重复指定缓存选项
caors_add_dependency(libuv OPTIONS LIBUV_BUILD_SHARED OFF LIBUV_BUILD_TESTS OFF)
# 仅本次取源码不等待锁，仍使用全局缓存和离线策略
caors_cache_source(src NAME libuv MARKER CMakeLists.txt TIMEOUT 0)
```

- 设置保存在本次 CMake 配置的全局属性中。子目录和同一构建中的其他目录均可使用。
  重复配置只更新给出的字段，对后续调用生效。配置本身不写宿主的 CMake 缓存、不建目录、不下载。
  独立运行的 CMake 进程须各自配置。
- `ROOT` 为绝对路径，`OFFLINE` 为布尔值，`TIMEOUT` 为等待缓存锁的非负整数秒数。
  `OFFLINE ON` 要求预填缓存，缺失时直接失败。它只控制 CAORS 的源码获取，无法限制第三方工程自己的网络访问。
- 两个通用入口逐项优先使用调用参数，再读取全局值。`OFFLINE OFF` 和 `TIMEOUT 0` 均是有效覆盖。
  未设置的字段在 `caors_add_dependency` 中沿用[默认值](#引入-cmake-子工程)，
  在 `caors_cache_source` 中报错。已加入的同名目标仍按[版本规则](#父子工程统一版本)复用。
- 通过 `add_subdirectory` 构建 CAORS 时，内置依赖也读取全局值，未设置的字段回退到
  [CAORS 工程选项](#配置与布局)。若显式开启 `CAORS_DEPENDENCY_OFFLINE`，内置依赖始终离线。

## 父子工程统一版本

在顶层加载 CaorsBuild 后、进入子目录前，按依赖名称声明本次配置使用的版本。
名称区分大小写。下面的示例用变量表示宿主已固定的地址和小写 SHA-256。

```cmake
find_package(CaorsBuild CONFIG REQUIRED)
caors_declare_dependency(example
  VERSION 2.1.0 URL "${parent_url}" SHA256 "${parent_sha256}")
add_subdirectory(child)
```

声明只记录来源，不下载或构建。子工程可提供独立构建时的默认来源，并声明兼容范围。

```cmake
caors_add_dependency(example
  VERSION 2.0.0 VERSION_RANGE "2.0...<3.0"
  URL "${child_url}" SHA256 "${child_sha256}"
  OPTIONS EXAMPLE_TESTS OFF)
caors_resolve_dependency(example PREFIX chosen)
message(STATUS "example ${chosen_VERSION} from ${chosen_URL} (${chosen_SHA256})")
```

独立构建选 2.0.0。嵌入上述父工程选 2.1.0，归档地址和摘要一同切换。
只依赖父工程时，可省略默认版本、地址和摘要。若不需要子工程目标，也可仅取源码。

```cmake
caors_cache_source(src NAME example VERSION_RANGE "2.0...<3.0"
  ROOT "${cache_root}" OFFLINE ON TIMEOUT 30 MARKER include/example.h)
```

- `caors_resolve_dependency`、`caors_cache_source`、`caors_add_dependency` 使用同一选择规则。
  首次声明或带版本的解析固定来源，直至本次 CMake 配置结束。没有可用来源时需提供 URL 和 SHA256。
- 版本由一至四段数字组成。单独指定 `VERSION` 默认精确匹配，可显式写 `EXACT`。
  `VERSION_RANGE` 与 `EXACT` 互斥。`2.0...2.1` 包含两端，`2.0...<2.1` 不含上限。
  默认版本与选中版本都须满足范围。范围不能用来自动搜索或下载最高版本。
- 同版本不同摘要、版本不兼容或尝试改锁均在配置时失败。相同内容保留首次选定的地址。
  离线策略、缓存根、锁超时与构建选项由使用方指定。
- 未参与版本声明的旧缓存调用仍按摘要独立缓存。一旦有锁定来源，未提供版本的显式摘要也必须与其匹配。
  仅对使用这些函数的源码请求生效。既有外部目标与已编译安装包仍需各自校验兼容性。

## 引入 CMake 子工程

宿主已启用第三方库所需语言，且归档的唯一顶层目录含有 `CMakeLists.txt` 时，可用
`caors_add_dependency`。下面假定宿主已固定 libuv 的下载地址和小写 SHA-256，且已创建 `app`。

```cmake
find_package(CaorsBuild CONFIG REQUIRED)
caors_add_dependency(libuv
  URL "${libuv_url}" SHA256 "${libuv_sha256}"
  ROOT "${PROJECT_SOURCE_DIR}/vendor/cache" OFFLINE OFF TIMEOUT 300
  OPTIONS LIBUV_BUILD_SHARED OFF LIBUV_BUILD_TESTS OFF LIBUV_BUILD_BENCH OFF)
target_link_libraries(app PRIVATE uv_a)
```

- 仅名称、`URL`、`SHA256` 必填。名称使用字母、数字、下划线或连字符。
  默认缓存根为 `${CMAKE_BINARY_DIR}/_deps/caors-cache`，允许下载，锁等待 300 秒。
  传入绝对 `ROOT` 可跨构建目录复用源码。离线构建显式传 `OFFLINE ON` 并预填缓存。
- 通过 `add_subdirectory(... EXCLUDE_FROM_ALL)` 引入上游目标，构建目录为首次调用处的
  `${CMAKE_CURRENT_BINARY_DIR}/_deps/<名称>-build`。宿主负责链接上游目标和安排安装。
- `OPTIONS` 按变量名、值成对传入。使用子工程普通变量并默认启用 CMP0077，封装本身不写宿主缓存。
  选项名使用普通标识符，避开 CMake 参数变量、`CMAKE_` 与 `_caors_` 前缀和接口关键字。
  上游显式改写缓存、强制覆盖选项或写入源码的项目需单独适配。
- 同一次配置中，首次调用决定来源与构建目录。同名且摘要和显式选项相同的请求复用已有目标，
  选项顺序无关。摘要或显式选项冲突会终止配置。调用方应统一从父工程指定影响构建的其他变量。
- 仅需源码、需要自定义入口或手工组装目标时，继续使用 `caors_cache_source`。

## 配置与布局

| 选项 | 默认值 | 含义 |
| --- | --- | --- |
| CAORS_DEPENDENCY_SOURCE_CACHE_DIR | 本仓库 vendor/cache | 可指定另一源码缓存根目录 |
| CAORS_DEPENDENCY_OFFLINE | OFF | ON 时不下载，缺少可用源码或归档即失败 |
| CAORS_DEPENDENCY_LOCK_TIMEOUT | 300 | 等待当前依赖锁的秒数，0 表示不等待 |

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

## 首次准备和离线构建

可以在有网络的 Linux 环境先配置以填充所需依赖：

```sh
cmake --preset linux-clang-release -DCAORS_BUILD_BENCHMARKS=ON
cmake --preset linux-clang-release -DCAORS_DEPENDENCY_OFFLINE=ON
```

其他 preset 指向相同缓存后即可离线配置；Windows 工具链初始化仍遵循[构建指南](build.md)。
离线机器可以预先复制同协议缓存的 archives 和 sources，不复制正在写入的目录、locks 或 staging。
只有归档也可离线解压；只有完整源码也可命中。路径和归档摘要必须匹配清单，不能改名绕过校验。

仅构建核心库和示例、完全不获取测试与基准依赖：

```sh
cmake --preset linux-clang-release -DCAORS_BUILD_TESTING=OFF -DCAORS_BUILD_BENCHMARKS=OFF -DCAORS_DEPENDENCY_OFFLINE=ON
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
CI 仅缓存 archives/sources，按平台、依赖集合及清单/缓存实现摘要区分；不缓存编译产物、锁或失败暂存。

## 来源与许可证

GLM 采用其 MIT 许可选项，许可文本在 `copying.txt`。Catch2 为 BSL-1.0，ctrack 为 MIT，上游许可文本分别位于源码根目录的 LICENSE.txt 和 LICENSE。
源码来源与固定提交见清单；迁移未升级版本，现有聚合代码与上游内容经比对一致，仅保留构建目录适配。
实际比对、缓存测试、构建及安装证据见[迁移记录](https://github.com/synchronized/caors-core/blob/9a7537ccc246cf985cc9440ba70d8e3f3e60f40c/docs/records/2026-10-20-dependency-source-cache.md)。
