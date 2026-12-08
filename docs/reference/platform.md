<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Platform

使用 `<caors/platform.h>` 可取得下列接口，链接目标为 `caors::caors`。所有查询位于 `caors::platform`。

| 入口 | 结果与适用场景 |
| --- | --- |
| `<caors/platform/detection.h>` | `#if CAORS_PLATFORM_WINDOWS`、`#if CAORS_ARCH_X86_64` 等 0/1 宏，描述编译目标。Web 与 Android 各自单列 |
| `<caors/platform/build_info.h>` | `target_os`、`target_arch`、`target_compiler`、`target_abi`、`target_stdlib` 可在编译期查询。clang-cl 对应 Clang 前端和 MSVC ABI。另提供 `pointer_bits` 与 `native_endian` |
| `page_size()` | 系统页大小，单位为字节。Windows 读取 `dwPageSize`，Linux 查询 `_SC_PAGESIZE`；单线程 Web 返回 65,536 字节的 WebAssembly 线性内存页。首次查询结果跨线程共享 |
| `available_processor_count()` | 每次读取逻辑处理器亲和性快照。Windows 统计单处理器组的进程硬亲和性掩码，Linux 读取进程主线程的亲和性，单线程 Web 返回 1。Windows 的软 CPU Set 偏好、线程级覆盖及容器 CPU 时间配额不折算成核心数 |
| `secure_random(output)` | 填满调用方的字节区间，空区间直接成功。失败应丢弃整段输出。Windows 使用系统 CNG，POSIX 使用系统熵，Web 使用宿主 Web Crypto。 |
| `query_support(cpu_feature)` | 查询 SSE2、AVX、AVX2、NEON 或 WebAssembly SIMD128。仅在返回 `support_status::supported` 时选择相应的已编译实现。未知与不支持均走基线实现 |

编译期配置中，`<caors/platform/config.h>` 提供后台线程和动态库能力，`<caors/base/config.h>` 提供异常开关和普通 `new` 的默认对齐。已有代码可继续包含 `<caors/config.h>` 并使用原有宏和 `caors::config` 常量。

两个系统信息函数返回 `result<T, std::error_code>`。失败保留 Windows 系统错误或 POSIX 的 errno；目标没有对应后端或 Windows 跨处理器组无法用单个掩码表示时，可用处理器数量返回 `std::errc::not_supported`。可用数量与页大小均可由不同线程查询。

Web 的 SIMD128 由模块编译配置决定。Windows 的 AVX 系列通过操作系统查询可用性，探测接口无法确认时返回 `unknown`。[Windows 处理器特性查询](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-isprocessorfeaturepresent)

动态库加载继续使用 `shared_library::open` 和 `library_errc`；后台线程及动态库开关见[编译期配置](config.md)。

## 虚拟地址区域

Windows 和 Linux 可用 `virtual_region::reserve(bytes)` 预留一段连续地址。`size()` 是向上取整到系统页的实际长度，`allocation_granularity()` 给出系统预留基址的对齐粒度。零长度或取整溢出返回错误。Web 和其他尚无 VM 后端的目标返回 `std::errc::not_supported`。

`commit(offset, bytes)` 使页可读写，`decommit(offset, bytes)` 回收完整页面，两者均要求非空、页对齐且在区域内。成功提交只保证访问权限。参数校验失败后仍可继续使用区域。进入系统调用后若失败，错误保留系统错误码，`can_modify()` 变为 false。目标范围的实际权限可能已改变，停止访问该范围并停止所有新页操作。此前已提交且在目标范围外的数据仍可使用。调用方负责与所有访问者同步。

对象独占 reservation 并支持移动。显式 `release()` 前须结束全部对象和借用。失败会保留基址及大小，可重试整个释放操作。析构或移动赋值替换旧区域时隐式释放一次，失败会向标准错误报告基址、大小和错误码，进程继续运行，该映射可能保留至进程退出。需要自行处理错误的调用方应先显式释放。完整声明见[公共头](../../include/caors/platform/virtual_memory.h)。
