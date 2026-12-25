<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Platform

使用 `<caors/platform.h>` 可取得下列接口，链接目标为 `caors::platform`。所有查询位于 `caors::platform`。

| 入口 | 结果与适用场景 |
| --- | --- |
| `<caors/platform/detection.h>` | `#if CAORS_PLATFORM_WINDOWS`、`#if CAORS_ARCH_X86_64` 等 0/1 宏，描述编译目标。Web 与 Android 各自单列 |
| `<caors/platform/config.h>` | 用 `CAORS_HAS_BACKGROUND_THREADS` 和 `CAORS_HAS_DYNAMIC_LIBRARIES` 判断线程和动态库能力 |
| `<caors/platform/build_info.h>` | `target_os`、`target_arch`、`target_compiler`、`target_abi`、`target_stdlib` 可在编译期查询。clang-cl 对应 Clang 前端和 MSVC ABI。另提供 `pointer_bits` 与 `native_endian` |
| `page_size()` | 系统页大小，单位为字节。Windows 读取 `dwPageSize`，Linux 和 Android 查询 `_SC_PAGESIZE`；单线程 Web 返回 65,536 字节的 WebAssembly 线性内存页。首次查询结果跨线程共享 |
| `available_processor_count()` | 每次读取逻辑处理器亲和性快照。Windows 统计单处理器组的进程硬亲和性掩码，Linux 和 Android 读取进程主线程的亲和性，单线程 Web 返回 1。Windows 的软 CPU Set 偏好、线程级覆盖及容器 CPU 时间配额不折算成核心数 |
| [`read_environment(name)`](#进程环境) | 按 UTF-8 名称查询进程环境，返回独立副本，区分缺失和空值。 |
| `secure_random(output)` | 填满调用方的字节区间，空区间直接成功。失败应丢弃整段输出。Windows 使用系统 CNG，POSIX 使用系统熵，Web 使用宿主 Web Crypto。 |
| `query_support(cpu_feature)` | 查询 SSE2、AVX、AVX2、NEON 或 WebAssembly SIMD128。Linux 和 Android 的 ARM 目标从 `AT_HWCAP` 读取 NEON 能力。仅在返回 `support_status::supported` 时选择相应的已编译实现。未知与不支持均走基线实现 |

`<caors/base/config.h>` 提供异常开关和普通 `new` 的默认对齐。已有代码可继续包含 `<caors/config.h>` 并使用原有宏和 `caors::config` 常量。

两个系统信息函数返回 `result<T, std::error_code>`。失败保留 Windows 系统错误或 POSIX 的 errno；目标没有对应后端或 Windows 跨处理器组无法用单个掩码表示时，可用处理器数量返回 `std::errc::not_supported`。可用数量与页大小均可由不同线程查询。

Android 和 Linux 分别使用 `CAORS_PLATFORM_ANDROID` 和 `CAORS_PLATFORM_LINUX`，两者互斥。`CAORS_PLATFORM_LINUX_KERNEL` 在两者上都为真。只有确认用户态接口也兼容时才共用分支，例如线程命名。Android 仍归入移动平台，Linux 归入桌面平台。

`CAORS_PLATFORM_APPLE` 仅包含已分类的 macOS 和 iOS。`CAORS_PLATFORM_DARWIN` 覆盖编译器标识的全部 Apple 目标，供共享 Darwin 调用约定的代码使用，不扩大已支持平台的范围。

Web 的 SIMD128 由模块编译配置决定。Windows 的 AVX 系列通过操作系统查询可用性，探测接口无法确认时返回 `unknown`。[Windows 处理器特性查询](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-isprocessorfeaturepresent)

动态库加载继续使用 `shared_library::open` 和 `library_errc`；后台线程及动态库开关见[编译期配置](config.md)。

## 跨模块构建配置

`<caors/platform/abi_config.h>` 提供当前翻译单元的 `abi_configuration`。这是一个内部链接的
`std::uint32_t` 数组对象，每个模块独立编译生成。仅用于同一受控构建中的兼容性初筛。
配置包含格式号、库版本、目标、工具链、字节序、指针宽度、基础布局、默认对齐、异常、
RTTI、静态链接、调试选项和标准库 ABI 等信息。

宿主在注册类型或交换 C++ 对象之前，通过约定的 C 入口把 `data()` 和 `size()` 交给插件。
双方须先约定基本调用约定、目标位数和该入口的签名。插件先验证元素个数，再比较每一个值，
不一致就拒绝继续。参见[插件入口](../../tests/meta/plugin_identity/private_types.cpp)
和[宿主加载测试](../../tests/meta/plugin_identity/plugin_identity_test.cpp)。

相同的配置不能证明任意结构体布局、第三方宏、运行时实例、身份域或协议兼容。
宿主仍要统一依赖配置和运行时，绑定共享类型键，并在卸载前释放对象、回调和借用。
不要序列化配置数组，也不要用它替代协议版本。

## 进程环境

包含 `<caors/platform/environment.h>`，链接 `caors::platform`。
`read_environment(name)` 返回 `result<std::optional<std::string>, std::error_code>`。
建议在启动时读取并保存所需值。调用时，宿主须保证其他线程或第三方库不会同时改写环境。

| 读取结果 | 含义 |
| --- | --- |
| `!result` | 失败，检查 `result.error()` |
| `result && !result->has_value()` | 变量不存在 |
| `result && result->has_value()` | `**result` 拥有值，允许空字符串 |

名称为空、含等号或内嵌零时返回 `invalid_argument`，非法 UTF-8 或未配对 UTF-16 代理项返回
`illegal_byte_sequence`。Windows 通过 [GetEnvironmentVariableW](https://learn.microsoft.com/windows/win32/api/processenv/nf-processenv-getenvironmentvariablew)
读取并严格转码，POSIX 要求名称和值均为 UTF-8。Web 查询工具链提供的虚拟进程环境，
不会尝试读取浏览器网址、本地存储或宿主配置。未支持的目标返回 `operation_not_supported`。
接口只读，变量名称、默认值和类型解析由调用方决定。

## 虚拟地址区域

Windows、Linux 和 Android 可用 `virtual_region::reserve(bytes)` 预留一段连续地址。`size()` 是向上取整到系统页的实际长度，`allocation_granularity()` 给出系统预留基址的对齐粒度。零长度或取整溢出返回错误。Web 和其他尚无 VM 后端的目标返回 `std::errc::not_supported`。

`commit(offset, bytes)` 使页可读写，`decommit(offset, bytes)` 回收完整页面，两者均要求非空、页对齐且在区域内。成功提交只保证访问权限。参数校验失败后仍可继续使用区域。进入系统调用后若失败，错误保留系统错误码，`can_modify()` 变为 false。目标范围的实际权限可能已改变，停止访问该范围并停止所有新页操作。此前已提交且在目标范围外的数据仍可使用。调用方负责与所有访问者同步。

对象独占 reservation 并支持移动。显式 `release()` 前须结束全部对象和借用。失败会保留基址及大小，可重试整个释放操作。析构或移动赋值替换旧区域时隐式释放一次，失败会向标准错误报告基址、大小和错误码，进程继续运行，该映射可能保留至进程退出。需要自行处理错误的调用方应先显式释放。完整声明见[公共头](../../include/caors/platform/virtual_memory.h)。
